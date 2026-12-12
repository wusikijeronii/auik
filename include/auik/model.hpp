#pragma once

#include <acul/algorithm.hpp>
#include <acul/assert.hpp>
#include <acul/functional/unique_function.hpp>
#include <acul/hash/hashmap.hpp>
#include <acul/hash/hashset.hpp>
#include <acul/hash/utils.hpp>
#include <acul/memory/alloc.hpp>
#include <acul/scalars.hpp>
#include <acul/string/string.hpp>
#include <acul/utility.hpp>
#include <acul/vector.hpp>
#include <amal/geometric.hpp>
#include <auik/symbol_export.h>

#define AUIK_MODEL_RECORD_ID_INVALID 0u
#define AUIK_MODEL_FIELD_ID_INVALID  0u

namespace auik
{
    namespace mqa
    {
        class model_query_builder;
    }

    class widget;
    struct model;
    struct model_binding;
    struct model_field;

    using model_id = u64;
    using model_record_id = u64;
    using model_field_id = u32;
    using model_pipeline_id = u64;

    enum class model_records_op : u8
    {
        create,
        destroy,
        move,
        order,
        reset
    };

    struct model_records_event
    {
        model_records_op op = model_records_op::reset;
        model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID;
        u32 from_index = 0u;
        u32 to_index = 0u;
        u32 count = 1u;
    };

    struct model_field_change
    {
        model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID;
        model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
    };

    struct model_field_change_batch
    {
        const model_field_change *changes = nullptr;
        u32 count = 0u;

        const model_field_change *begin() const { return changes; }
        const model_field_change *end() const { return changes ? changes + count : nullptr; }
        explicit operator bool() const { return changes && count != 0u; }
    };

    struct model_batch_data
    {
        const void *data = nullptr;
        const void *const *items = nullptr;
        u32 stride = 0u;
        u32 count = 0u;

        bool contiguous() const { return data != nullptr && stride != 0u; }
        bool indexed() const { return items != nullptr; }
        explicit operator bool() const { return count != 0u && (contiguous() || indexed()); }
    };

    struct model_binding;
    struct model_field_model_binding
    {
        model_binding *binding = nullptr;
        model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID;
    };
    AUIK_EXPORT void dispatch_model_field(model_field &field);

    struct model_field
    {
        using model_binding_container = acul::vector<model_field_model_binding>;
        using value_type = model_field_model_binding;
        using iterator = model_binding_container::iterator;
        using const_iterator = model_binding_container::const_iterator;
        using model_binding_iterator = model_binding_container::iterator;
        using const_model_binding_iterator = model_binding_container::const_iterator;

        model_field_id id = AUIK_MODEL_FIELD_ID_INVALID;
        model_binding_container model_bindings;

        virtual ~model_field() = default;
        virtual void *data() { return nullptr; }
        virtual const void *data() const { return nullptr; }
        virtual u32 size() const { return 0u; }
        virtual void release() { acul::release(this); }

        template <class T>
        T *as()
        {
            return static_cast<T *>(data());
        }

        template <class T>
        const T *as() const
        {
            return static_cast<const T *>(data());
        }

        iterator begin() { return model_bindings.begin(); }
        iterator end() { return model_bindings.end(); }
        const_iterator begin() const { return model_bindings.begin(); }
        const_iterator end() const { return model_bindings.end(); }
        const_iterator cbegin() const { return model_bindings.cbegin(); }
        const_iterator cend() const { return model_bindings.cend(); }
        model_binding_iterator model_bindings_begin() { return model_bindings.begin(); }
        model_binding_iterator model_bindings_end() { return model_bindings.end(); }
        const_model_binding_iterator model_bindings_begin() const { return model_bindings.begin(); }
        const_model_binding_iterator model_bindings_end() const { return model_bindings.end(); }
        const_model_binding_iterator model_bindings_cbegin() const { return model_bindings.cbegin(); }
        const_model_binding_iterator model_bindings_cend() const { return model_bindings.cend(); }
    };

    struct model_ref_field final : model_field
    {
        void *ptr = nullptr;
        u32 byte_size = 0u;

        model_ref_field() = default;
        model_ref_field(model_field_id field_id, void *field_data, u32 field_size)
            : ptr(field_data), byte_size(field_size)
        {
            id = field_id;
        }

        void *data() override { return ptr; }
        const void *data() const override { return ptr; }
        u32 size() const override { return byte_size; }
        void release() override { acul::release(this); }
    };

    template <class T>
    struct model_value_field final : model_field
    {
        T value{};

        model_value_field() = default;
        explicit model_value_field(model_field_id field_id) { id = field_id; }
        model_value_field(model_field_id field_id, T field_value) : value(acul::move(field_value)) { id = field_id; }

        template <class U>
        void set_value(U &&next)
        {
            value = T(acul::forward<U>(next));
            dispatch_model_field(*this);
        }

        void *data() override { return &value; }
        const void *data() const override { return &value; }
        u32 size() const override { return sizeof(T); }
        void release() override { acul::release(this); }
    };

    template <class T, class... Args>
    inline model_value_field<T> *make_model_field(model_field_id field_id, Args &&...args)
    {
        return acul::alloc<model_value_field<T>>(field_id, T(acul::forward<Args>(args)...));
    }

    struct model_record
    {
        using field_container = acul::vector<model_field *>;
        using value_type = model_field *;
        using iterator = field_container::iterator;
        using const_iterator = field_container::const_iterator;

        model_record_id id = AUIK_MODEL_RECORD_ID_INVALID;
        void *data = nullptr;
        field_container fields;

        template <class T>
        T *as()
        {
            return static_cast<T *>(data);
        }

        template <class T>
        const T *as() const
        {
            return static_cast<const T *>(data);
        }

        iterator begin() { return fields.begin(); }
        iterator end() { return fields.end(); }
        const_iterator begin() const { return fields.begin(); }
        const_iterator end() const { return fields.end(); }
        const_iterator cbegin() const { return fields.cbegin(); }
        const_iterator cend() const { return fields.cend(); }
    };

    using PFN_model_record_id = model_record_id (*)(model_record &record);
    using PFN_model_field_data_batch = model_batch_data (*)(const model_record_id *record_ids, u32 count,
                                                            model_field_id field_id, void *data);
    using PFN_present_model_record = void (*)(model_binding *binding, model_record &record, u32 record_index,
                                              widget **widgets, u32 widget_count, void *data);

    struct model_record_presenter
    {
        void *data = nullptr;
        acul::vector<model_field_id> field_ids;
        PFN_present_model_record present_record = nullptr;
    };

    AUIK_EXPORT model_record_id make_generated_model_record_id(model_record &record);

    AUIK_EXPORT model_field *find_model_field(model_record &record, model_field_id field_id);
    AUIK_EXPORT const model_field *find_model_field(const model_record &record, model_field_id field_id);

    struct model
    {
        using record_container = acul::vector<model_record>;
        using record_index_container = acul::hashmap<model_record_id, u32>;
        using binding_container = acul::vector<model_binding *>;
        using value_type = model_record;
        using iterator = record_container::iterator;
        using const_iterator = record_container::const_iterator;
        using binding_iterator = binding_container::iterator;
        using const_binding_iterator = binding_container::const_iterator;

        void *data = nullptr;
        PFN_model_record_id make_record_id_cb = make_generated_model_record_id;
        PFN_model_field_data_batch field_data_batch_callback = nullptr;
        record_container records;
        record_index_container record_indices;
        binding_container bindings;

        template <class T>
        T *as()
        {
            return static_cast<T *>(data);
        }

        template <class T>
        const T *as() const
        {
            return static_cast<const T *>(data);
        }

        inline u32 record_count() const { return static_cast<u32>(records.size()); }

        mqa::model_query_builder query() const;

        inline model_record_id record_id_at(u32 index) const
        {
            return index < records.size() ? records[index].id : AUIK_MODEL_RECORD_ID_INVALID;
        }

        inline u32 record_index(model_record_id record_id) const
        {
            const auto it = record_indices.find(record_id);
            if (it != record_indices.end()) return it->second;
            return 0xFFFFFFFFu;
        }

        inline u32 field_count() const { return records.empty() ? 0u : static_cast<u32>(records[0].fields.size()); }

        inline model_field_id field_id_at(u32 index) const
        {
            if (records.empty() || index >= records[0].fields.size()) return AUIK_MODEL_FIELD_ID_INVALID;
            return records[0].fields[index] ? records[0].fields[index]->id : AUIK_MODEL_FIELD_ID_INVALID;
        }
        inline u32 field_index(model_field_id field_id) const
        {
            const u32 count = field_count();
            for (u32 index = 0; index < count; ++index)
                if (field_id_at(index) == field_id) return index;
            return 0xFFFFFFFFu;
        }

        inline model_record *find_record(model_record_id record_id)
        {
            const u32 index = record_index(record_id);
            return index < records.size() ? &records[index] : nullptr;
        }

        inline const model_record *find_record(model_record_id record_id) const
        {
            const u32 index = record_index(record_id);
            return index < records.size() ? &records[index] : nullptr;
        }

        inline void *field_data(model_record_id record_id, model_field_id field_id)
        {
            auto *record = find_record(record_id);
            auto *field = record ? find_model_field(*record, field_id) : nullptr;
            return field ? field->data() : nullptr;
        }

        inline const void *field_data(model_record_id record_id, model_field_id field_id) const
        {
            const auto *record = find_record(record_id);
            const auto *field = record ? find_model_field(*record, field_id) : nullptr;
            return field ? field->data() : nullptr;
        }

        AUIK_EXPORT bool write_field(model_record_id record_id, model_field_id field_id, const void *src);

        inline model_batch_data field_data_batch(const model_record_id *record_ids, u32 count,
                                                 model_field_id field_id) const
        {
            if (field_data_batch_callback) return field_data_batch_callback(record_ids, count, field_id, data);
            return {};
        }

        inline void dispatch_records(const model_records_event &event);

        inline model_record_id make_record_id(model_record &record)
        {
            return make_record_id_cb ? make_record_id_cb(record) : record.id;
        }

        inline model_record &add_record(model_record record)
        {
            record.id = make_record_id(record);
            records.push_back(acul::move(record));
            if (records.back().id != AUIK_MODEL_RECORD_ID_INVALID)
            {
                record_indices.emplace(records.back().id, static_cast<u32>(records.size() - 1u));
            }
            return records.back();
        }

        inline model_record &add_record(model_record_id record_id, void *data)
        {
            model_record record{};
            record.id = record_id;
            record.data = data;
            return add_record(acul::move(record));
        }

        iterator begin() { return records.begin(); }
        iterator end() { return records.end(); }
        const_iterator begin() const { return records.begin(); }
        const_iterator end() const { return records.end(); }
        const_iterator cbegin() const { return records.cbegin(); }
        const_iterator cend() const { return records.cend(); }

        binding_iterator bindings_begin() { return bindings.begin(); }
        binding_iterator bindings_end() { return bindings.end(); }
        const_binding_iterator bindings_begin() const { return bindings.begin(); }
        const_binding_iterator bindings_end() const { return bindings.end(); }
        const_binding_iterator bindings_cbegin() const { return bindings.cbegin(); }
        const_binding_iterator bindings_cend() const { return bindings.cend(); }
    };

    inline model_field *add_model_field(model_record &record, model_field *field)
    {
        if (!field) return nullptr;
        record.fields.push_back(field);
        return field;
    }

    AUIK_EXPORT void release_model_record_fields(model_record &record);

    template <class T = acul::string>
    inline model_value_field<T> *get_value_model_field(model *model,
                                                       model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID,
                                                       model_field_id field_id = 1u)
    {
        if (!model || model->records.empty()) return nullptr;
        auto *record = record_id == AUIK_MODEL_RECORD_ID_INVALID ? &model->records[0] : model->find_record(record_id);
        auto *field = record ? find_model_field(*record, field_id) : nullptr;
        return field ? static_cast<model_value_field<T> *>(field) : nullptr;
    }

    template <class T = acul::string>
    inline const model_value_field<T> *get_value_model_field(const model *model,
                                                             model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID,
                                                             model_field_id field_id = 1u)
    {
        if (!model || model->records.empty()) return nullptr;
        const auto *record =
            record_id == AUIK_MODEL_RECORD_ID_INVALID ? &model->records[0] : model->find_record(record_id);
        const auto *field = record ? find_model_field(*record, field_id) : nullptr;
        return field ? static_cast<const model_value_field<T> *>(field) : nullptr;
    }

    namespace mqa
    {
        template <class T>
        struct model_value_query_access
        {
            static const T *get(const model_field *field)
            {
                return field ? &static_cast<const model_value_field<T> *>(field)->value : nullptr;
            }
        };

        template <class T>
        struct model_ref_query_access
        {
            static const T *get(const model_field *field)
            {
                const auto *ref = static_cast<const model_ref_field *>(field);
                return ref && ref->ptr && ref->byte_size == sizeof(T) ? static_cast<const T *>(ref->ptr) : nullptr;
            }
        };

        template <class Q>
        inline u32 query_begin_index(const Q &query)
        {
            if constexpr (requires { query.begin_index(); }) return query.begin_index();
            return 0u;
        }

        template <class Q>
        inline u32 query_end_index(const Q &query, u32 record_count)
        {
            if constexpr (requires { query.end_index(); })
            {
                const u32 end = query.end_index();
                return end < record_count ? end : record_count;
            }
            return record_count;
        }

        template <class T, class P, class A = model_value_query_access<T>>
        struct model_field_query
        {
            model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
            P predicate;
            u32 field_index = 0xFFFFFFFFu;

            void prepare(const model &model) { field_index = model.field_index(field_id); }

            bool matches(const model_record &record) const
            {
                if (field_index >= record.fields.size()) return false;
                const auto *field = record.fields[field_index];
                if (!field || field->id != field_id) return false;
                const auto *value = A::get(field);
                return value && predicate(*value);
            }
        };

        template <class P>
        struct model_record_id_query
        {
            P predicate;

            void prepare(const model &) {}
            bool matches(const model_record &record) const { return predicate(record.id); }
        };

        template <class L, class R>
        struct model_query_all
        {
            L left;
            R right;

            void prepare(const model &model)
            {
                left.prepare(model);
                right.prepare(model);
            }

            bool matches(const model_record &record) const { return left.matches(record) && right.matches(record); }

            u32 begin_index() const
            {
                const u32 left_begin = query_begin_index(left);
                const u32 right_begin = query_begin_index(right);
                return left_begin > right_begin ? left_begin : right_begin;
            }

            u32 end_index() const
            {
                const u32 left_end = query_end_index(left, 0xFFFFFFFFu);
                const u32 right_end = query_end_index(right, 0xFFFFFFFFu);
                return left_end < right_end ? left_end : right_end;
            }
        };

        template <class L, class R>
        struct model_query_any
        {
            L left;
            R right;

            void prepare(const model &model)
            {
                left.prepare(model);
                right.prepare(model);
            }

            bool matches(const model_record &record) const { return left.matches(record) || right.matches(record); }

            u32 begin_index() const
            {
                const u32 left_begin = query_begin_index(left);
                const u32 right_begin = query_begin_index(right);
                return left_begin < right_begin ? left_begin : right_begin;
            }

            u32 end_index() const
            {
                const u32 left_end = query_end_index(left, 0xFFFFFFFFu);
                const u32 right_end = query_end_index(right, 0xFFFFFFFFu);
                return left_end > right_end ? left_end : right_end;
            }
        };

        template <class T>
        struct model_query_equal
        {
            T value;
            bool operator()(const T &candidate) const { return candidate == value; }
        };

        template <class T>
        struct model_query_not_equal
        {
            T value;
            bool operator()(const T &candidate) const { return candidate != value; }
        };

        template <class T>
        struct model_query_in
        {
            acul::hashset<T> values;
            bool operator()(const T &candidate) const { return values.count(candidate) != 0u; }
        };

        struct model_record_id_in_query
        {
            acul::hashset<model_record_id> values;
            u32 first_record = 0u;
            u32 last_record = 0u;

            void prepare(const model &model)
            {
                first_record = model.record_count();
                last_record = 0u;
                for (model_record_id record_id : values)
                {
                    const u32 index = model.record_index(record_id);
                    if (index >= model.record_count()) continue;
                    if (index < first_record) first_record = index;
                    if (index + 1u > last_record) last_record = index + 1u;
                }
                if (first_record == model.record_count()) first_record = last_record = 0u;
            }

            bool matches(const model_record &record) const { return values.count(record.id) != 0u; }
            u32 begin_index() const { return first_record; }
            u32 end_index() const { return last_record; }
        };

        template <class T, class P, class A = model_value_query_access<T>>
        inline auto where(model_field_id field_id, P predicate)
        {
            return model_field_query<T, P, A>{field_id, acul::move(predicate)};
        }

        template <class T, class P>
        inline auto where_ref(model_field_id field_id, P predicate)
        {
            return where<T, P, model_ref_query_access<T>>(field_id, acul::move(predicate));
        }

        template <class P>
        inline auto where_record_id(P predicate)
        {
            return model_record_id_query<P>{acul::move(predicate)};
        }

        template <class T>
        inline auto equal(model_field_id field_id, T value)
        {
            return where<T>(field_id, model_query_equal<T>{acul::move(value)});
        }

        template <class T>
        inline auto not_equal(model_field_id field_id, T value)
        {
            return where<T>(field_id, model_query_not_equal<T>{acul::move(value)});
        }

        inline auto record_id_equal(model_record_id record_id)
        {
            return where_record_id(model_query_equal<model_record_id>{record_id});
        }

        inline auto record_id_not_equal(model_record_id record_id)
        {
            return where_record_id(model_query_not_equal<model_record_id>{record_id});
        }

        template <class R>
        inline auto record_id_in(const R &record_ids)
        {
            model_record_id_in_query query;
            for (model_record_id record_id : record_ids) query.values.emplace(record_id);
            return query;
        }

        inline auto record_id_in(const model_record_id *record_ids, size_t count)
        {
            model_record_id_in_query query;
            query.values.reserve(count);
            if (record_ids)
                for (size_t index = 0u; index < count; ++index) query.values.emplace(record_ids[index]);
            return query;
        }

        template <class T, class range>
        inline auto field_in(model_field_id field_id, const range &values)
        {
            model_query_in<T> predicate;
            for (const auto &value : values) predicate.values.emplace(value);
            return where<T>(field_id, acul::move(predicate));
        }

        template <class Q>
        inline Q all(Q query)
        {
            return query;
        }

        template <class First, class Second, class... Rest>
        inline auto all(First first, Second second, Rest... rest)
        {
            auto right = all(acul::move(second), acul::move(rest)...);
            return model_query_all<First, decltype(right)>{acul::move(first), acul::move(right)};
        }

        template <class Q>
        inline Q any(Q query)
        {
            return query;
        }

        template <class First, class Second, class... Rest>
        inline auto any(First first, Second second, Rest... rest)
        {
            auto right = any(acul::move(second), acul::move(rest)...);
            return model_query_any<First, decltype(right)>{acul::move(first), acul::move(right)};
        }

        template <class Q>
        inline void select_model_records(const model &model, Q query, acul::vector<model_record_id> &out)
        {
            out.clear();
            query.prepare(model);
            const u32 begin = query_begin_index(query);
            const u32 end = query_end_index(query, model.record_count());
            if (begin >= end) return;
            out.reserve(end - begin);
            for (u32 index = begin; index < end; ++index)
                if (query.matches(model.records[index])) out.push_back(model.records[index].id);
        }

        template <class Q>
        inline acul::vector<model_record_id> select_model_records(const model &model, Q query)
        {
            acul::vector<model_record_id> result;
            select_model_records(model, acul::move(query), result);
            return result;
        }

        template <class T, class P, class A = model_value_query_access<T>>
        struct model_relation
        {
            model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
            P parent_selector;
            u32 field_index = 0xFFFFFFFFu;

            void prepare(const model &model) { field_index = model.field_index(field_id); }

            bool parent_id(const model_record &record, model_record_id &out) const
            {
                if (field_index >= record.fields.size()) return false;
                const auto *field = record.fields[field_index];
                if (!field || field->id != field_id) return false;
                const auto *value = A::get(field);
                if (!value) return false;
                out = static_cast<model_record_id>(parent_selector(*value));
                return true;
            }
        };

        template <class T, class PS, class A = model_value_query_access<T>>
        inline auto relation(model_field_id field_id, PS parent_selector)
        {
            return model_relation<T, PS, A>{field_id, acul::move(parent_selector)};
        }

        template <class S, class R>
        struct model_recursive_query
        {
            S seed;
            R relation;
            bool include_seed = true;
            acul::hashset<model_record_id> records;

            void prepare(const model &model)
            {
                records.clear();
                seed.prepare(model);
                relation.prepare(model);

                acul::hashmap<model_record_id, acul::vector<model_record_id>> children;
                children.reserve(model.records.size());
                acul::vector<model_record_id> stack;
                for (const auto &record : model.records)
                {
                    model_record_id parent = AUIK_MODEL_RECORD_ID_INVALID;
                    if (relation.parent_id(record, parent)) children[parent].push_back(record.id);
                    if (seed.matches(record) && records.emplace(record.id).second) stack.push_back(record.id);
                }

                acul::hashset<model_record_id> seed_records;
                if (!include_seed) seed_records = records;
                while (!stack.empty())
                {
                    const model_record_id parent = stack.back();
                    stack.pop_back();
                    const auto children_it = children.find(parent);
                    if (children_it == children.end()) continue;
                    for (model_record_id child : children_it->second)
                        if (records.emplace(child).second) stack.push_back(child);
                }
                if (!include_seed)
                    for (model_record_id record_id : seed_records) records.erase(record_id);
            }

            bool matches(const model_record &record) const { return records.count(record.id) != 0u; }
        };

        template <class S, class R>
        inline auto recursive(S seed, R relation, bool include_seed = true)
        {
            return model_recursive_query<S, R>{acul::move(seed), acul::move(relation), include_seed};
        }

        template <class R>
        struct model_ordered_recursive_query
        {
            acul::vector<model_record_id> roots;
            R relation;
            bool include_roots = true;
            acul::hashset<model_record_id> records;
            u32 first_record = 0u;
            u32 last_record = 0u;

            void prepare(const model &model)
            {
                records.clear();
                first_record = model.record_count();
                last_record = 0u;
                relation.prepare(model);
                acul::hashset<model_record_id> visited;
                visited.reserve(roots.size());

                for (model_record_id root : roots)
                {
                    const u32 root_index = model.record_index(root);
                    if (root_index >= model.records.size() || !visited.emplace(root).second) continue;
                    if (root_index < first_record) first_record = root_index;
                    if (root_index + 1u > last_record) last_record = root_index + 1u;
                    if (include_roots) records.emplace(root);

                    for (u32 index = root_index + 1u; index < model.records.size(); ++index)
                    {
                        const auto &record = model.records[index];
                        model_record_id parent = AUIK_MODEL_RECORD_ID_INVALID;
                        if (!relation.parent_id(record, parent) || visited.count(parent) == 0u) break;
                        visited.emplace(record.id);
                        records.emplace(record.id);
                        if (index + 1u > last_record) last_record = index + 1u;
                    }
                }

                if (first_record == model.record_count()) first_record = last_record = 0u;
            }

            bool matches(const model_record &record) const { return records.count(record.id) != 0u; }
            u32 begin_index() const { return first_record; }
            u32 end_index() const { return last_record; }
        };

        template <class R>
        inline auto recursive_ordered(model_record_id root, R relation, bool include_root = true)
        {
            acul::vector<model_record_id> roots{root};
            return model_ordered_recursive_query<R>{acul::move(roots), acul::move(relation), include_root};
        }

        template <class R>
        inline auto recursive_ordered(acul::vector<model_record_id> roots, R relation, bool include_roots = true)
        {
            return model_ordered_recursive_query<R>{acul::move(roots), acul::move(relation), include_roots};
        }

        template <class R>
        inline void select_model_records(const model &model, model_ordered_recursive_query<R> query,
                                         acul::vector<model_record_id> &out)
        {
            out.clear();
            query.relation.prepare(model);

            acul::vector<u32> root_indices;
            root_indices.reserve(query.roots.size());
            for (model_record_id root : query.roots)
            {
                const u32 index = model.record_index(root);
                if (index < model.record_count()) root_indices.push_back(index);
            }
            acul::sort(root_indices.begin(), root_indices.end());

            u32 covered_end = 0u;
            for (u32 root_index : root_indices)
            {
                if (root_index < covered_end) continue;

                u32 subtree_end = root_index + 1u;
                while (subtree_end < model.record_count())
                {
                    model_record_id parent_id = AUIK_MODEL_RECORD_ID_INVALID;
                    if (!query.relation.parent_id(model.records[subtree_end], parent_id)) break;
                    const u32 parent_index = model.record_index(parent_id);
                    if (parent_index < root_index || parent_index >= subtree_end) break;
                    ++subtree_end;
                }

                const u32 first = query.include_roots ? root_index : root_index + 1u;
                out.reserve(out.size() + subtree_end - first);
                for (u32 index = first; index < subtree_end; ++index) out.push_back(model.records[index].id);
                covered_end = subtree_end;
            }
        }

        template <class R>
        inline acul::vector<model_record_id> select_model_records(const model &model,
                                                                  model_ordered_recursive_query<R> query)
        {
            acul::vector<model_record_id> result;
            select_model_records(model, acul::move(query), result);
            return result;
        }

        template <class Q>
        struct model_query_until
        {
            Q query;
            bool inclusive = false;

            void prepare(const model &model) { query.prepare(model); }
            bool matches(const model_record &record) const { return query.matches(record); }
        };

        template <class Q>
        inline auto until(Q query)
        {
            return model_query_until<Q>{acul::move(query), false};
        }

        template <class Q>
        inline auto through(Q query)
        {
            return model_query_until<Q>{acul::move(query), true};
        }

        template <class Q, class S>
        inline void select_model_records(const model &model, Q query, model_query_until<S> stop,
                                         acul::vector<model_record_id> &out)
        {
            out.clear();
            query.prepare(model);
            stop.prepare(model);
            const u32 begin = query_begin_index(query);
            const u32 end = query_end_index(query, model.record_count());
            if (begin >= end) return;
            out.reserve(end - begin);
            for (u32 index = begin; index < end; ++index)
            {
                const auto &record = model.records[index];
                if (stop.matches(record))
                {
                    if (stop.inclusive && query.matches(record)) out.push_back(record.id);
                    break;
                }
                if (query.matches(record)) out.push_back(record.id);
            }
        }

        template <class Q, class S>
        inline acul::vector<model_record_id> select_model_records(const model &model, Q query,
                                                                  model_query_until<S> stop)
        {
            acul::vector<model_record_id> result;
            select_model_records(model, acul::move(query), acul::move(stop), result);
            return result;
        }

        template <class Q>
        inline model_record_id select_first_model_record(const model &model, Q query)
        {
            query.prepare(model);
            const u32 begin = query_begin_index(query);
            const u32 end = query_end_index(query, model.record_count());
            for (u32 index = begin; index < end; ++index)
                if (query.matches(model.records[index])) return model.records[index].id;
            return AUIK_MODEL_RECORD_ID_INVALID;
        }

        namespace field
        {
            struct record_id
            {
            };

            template <class T>
            struct value
            {
                model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
            };

            inline constexpr record_id id{};

            template <class T>
            inline value<T> get_value(model_field_id field_id)
            {
                return {field_id};
            }
        } // namespace field

        class model_record_id_where_builder
        {
        public:
            explicit model_record_id_where_builder(const model &model) : _model(model) {}

            template <class range>
            acul::vector<model_record_id> in(const range &record_ids) const
            {
                return select_model_records(_model, record_id_in(record_ids));
            }

            acul::vector<model_record_id> in(const model_record_id *record_ids, size_t count) const
            {
                return select_model_records(_model, record_id_in(record_ids, count));
            }

        private:
            const model &_model;
        };

        template <class T>
        class model_field_where_builder
        {
        public:
            model_field_where_builder(const model &model, model_field_id field_id) : _model(model), _field_id(field_id)
            {
            }

            template <class range>
            acul::vector<model_record_id> in(const range &values) const
            {
                return select_model_records(_model, field_in<T>(_field_id, values));
            }

        private:
            const model &_model;
            model_field_id _field_id = AUIK_MODEL_FIELD_ID_INVALID;
        };

        class model_query_builder
        {
        public:
            explicit model_query_builder(const model &model) : _model(model) {}

            model_query_builder all() const { return *this; }
            model_record_id_where_builder where(field::record_id) const
            {
                return model_record_id_where_builder(_model);
            }

            template <class T>
            model_field_where_builder<T> where(field::value<T> value) const
            {
                return model_field_where_builder<T>(_model, value.field_id);
            }

        private:
            const model &_model;
        };
    } // namespace mqa

    inline mqa::model_query_builder model::query() const { return mqa::model_query_builder(*this); }

    using PFN_model_pipeline_process = bool (*)(void *data, const void *src, void *dst);
    struct model_pipeline_node
    {
        model_pipeline_id id = 0u;
        PFN_model_pipeline_process process = nullptr;
        PFN_model_pipeline_process process_reverse = nullptr;
        u32 src_size = 0u;
        u32 dst_size = 0u;
        void *data = nullptr;
        model_pipeline_node *next = nullptr;
    };

    struct model_pipeline_cache_key
    {
        model_id model_id = 0u;
        model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID;
        model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
        model_pipeline_id pipeline_id = 0u;
    };

    inline bool operator==(const model_pipeline_cache_key &a, const model_pipeline_cache_key &b)
    {
        return a.model_id == b.model_id && a.record_id == b.record_id && a.field_id == b.field_id &&
               a.pipeline_id == b.pipeline_id;
    }

    using PFN_destroy_model_pipeline_cache_value = void (*)(void *);

    struct model_pipeline_cache_entry
    {
        model_pipeline_cache_key key;
        void *data = nullptr;
        u32 size = 0u;
        PFN_destroy_model_pipeline_cache_value destroy = nullptr;
    };

    using PFN_destroy_model = void (*)(model *);
    using PFN_destroy_model_pipeline = void (*)(model_pipeline_node *);

    struct model_db
    {
        struct model_entry
        {
            model_id id = 0u;
            model model;
            PFN_destroy_model destroy = nullptr;
        };

        struct pipeline_entry
        {
            u64 id = 0u;
            model_pipeline_node *pipeline = nullptr;
            PFN_destroy_model_pipeline destroy = nullptr;
        };

        using model_container = acul::hashmap<model_id, model_entry>;
        using pipeline_container = acul::hashmap<u64, pipeline_entry>;
        using binding_container = acul::vector<model_binding *>;
        using model_iterator = model_container::iterator;
        using const_model_iterator = model_container::const_iterator;
        using pipeline_iterator = pipeline_container::iterator;
        using const_pipeline_iterator = pipeline_container::const_iterator;

        model_container models;
        pipeline_container pipelines;
        acul::vector<u8> _pipeline_allocation_pool;
        acul::vector<model_pipeline_cache_entry> _pipeline_cache_entries;
        u32 _pipeline_allocation_input_stride = 0u;
        u32 _pipeline_allocation_count = 0u;
        u32 _pipeline_cache_scope_depth = 0u;
        bool synced = false;

        ~model_db() { clear(); }

        AUIK_EXPORT void clear();
        // takes ownership of binding and activates it for this database.
        AUIK_EXPORT bool register_binding(struct model_binding *binding);
        AUIK_EXPORT bool unregister_binding(struct model_binding *binding);

    private:
        binding_container _bindings;

    public:
        model_iterator models_begin() { return models.begin(); }
        model_iterator models_end() { return models.end(); }
        const_model_iterator models_begin() const { return models.begin(); }
        const_model_iterator models_end() const { return models.end(); }
        const_model_iterator models_cbegin() const { return models.cbegin(); }
        const_model_iterator models_cend() const { return models.cend(); }

        pipeline_iterator pipelines_begin() { return pipelines.begin(); }
        pipeline_iterator pipelines_end() { return pipelines.end(); }
        const_pipeline_iterator pipelines_begin() const { return pipelines.begin(); }
        const_pipeline_iterator pipelines_end() const { return pipelines.end(); }
        const_pipeline_iterator pipelines_cbegin() const { return pipelines.cbegin(); }
        const_pipeline_iterator pipelines_cend() const { return pipelines.cend(); }
    };

    struct model_field_access
    {
        model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID;
        model_field_id field_id = AUIK_MODEL_FIELD_ID_INVALID;
        model_pipeline_node *pipeline = nullptr;
    };

    using PFN_model_binding_dispatch = void (*)(model_binding *, const model_records_event &);
    using PFN_model_binding_field_dispatch = void (*)(model_binding *, model_record_id, model_field_id);
    using PFN_model_binding_field_batch_dispatch = void (*)(model_binding *, const model_field_change_batch &);
    using PFN_model_binding_access_field = bool (*)(model_binding *, model_record_id, model_field_id,
                                                    model_field_access *);

    struct model_binding
    {
        model_db *db = nullptr;
        model_id model_id = 0u;
        acul::vector<model_record_id> records;
        void *access_data = nullptr;
        model_field_access default_access;
        model_record_presenter presenter;
        acul::unique_function<void(const model_records_event &)> on_records = nullptr;
        acul::unique_function<void(model_record_id, model_field_id)> on_field_change = nullptr;
        acul::unique_function<void(const model_field_change_batch &)> on_field_change_batch = nullptr;
        PFN_model_binding_dispatch on_dispatch = nullptr;
        PFN_model_binding_field_dispatch on_field_dispatch = nullptr;
        PFN_model_binding_field_batch_dispatch on_field_batch_dispatch = nullptr;
        PFN_model_binding_access_field access_field = nullptr;
    };

    inline model *find_model(const model_db *db, model_id id)
    {
        if (!db) return nullptr;
        const auto it = db->models.find(id);
        return it != db->models.end() ? const_cast<model *>(&it->second.model) : nullptr;
    }

    inline const model *find_const_model(const model_db *db, model_id id)
    {
        if (!db) return nullptr;
        const auto it = db->models.find(id);
        return it != db->models.end() ? &it->second.model : nullptr;
    }

    inline model_pipeline_node *find_model_pipeline(const model_db *db, u64 id)
    {
        if (!db) return nullptr;
        const auto it = db->pipelines.find(id);
        return it != db->pipelines.end() ? it->second.pipeline : nullptr;
    }

    AUIK_EXPORT bool register_model(model_db *db, model_id id, model model, PFN_destroy_model destroy = nullptr);
    AUIK_EXPORT bool unregister_model(model_db *db, model_id id);
    AUIK_EXPORT bool register_model_pipeline(model_db *db, u64 id, model_pipeline_node *pipeline,
                                             PFN_destroy_model_pipeline destroy = nullptr);
    AUIK_EXPORT void destroy_model_fields(model *model);
    AUIK_EXPORT model_id make_generated_model_id();

    template <class T>
    inline model *make_value_model(model_db *db, model_id model_id = 0u, model_field_id field_id = 1u, T value = {})
    {
        if (!db) return nullptr;
        if (model_id == 0u) model_id = make_generated_model_id();
        if (find_model(db, model_id)) return nullptr;
        model model{};
        model.make_record_id_cb = make_generated_model_record_id;

        model_record record{};
        auto *field = make_model_field<T>(field_id, acul::move(value));
        add_model_field(record, field);
        model.add_record(acul::move(record));

        if (!register_model(db, model_id, acul::move(model), destroy_model_fields))
        {
            field->release();
            return nullptr;
        }
        return find_model(db, model_id);
    }

    AUIK_EXPORT u32 get_model_pipeline_intermediate_stride(model_pipeline_node *pipeline);
    AUIK_EXPORT void sync_model_db(model_db *db);
    AUIK_EXPORT void clear_model_db(model_db *db);
    AUIK_EXPORT bool model_pipeline_cache_active(const model_db *db);
    AUIK_EXPORT void begin_model_pipeline_cache(model_db *db);
    AUIK_EXPORT void end_model_pipeline_cache(model_db *db);
    AUIK_EXPORT const model_pipeline_cache_entry *find_model_pipeline_cache_entry(const model_db *db,
                                                                                  const model_pipeline_cache_key &key);

    template <class T>
    inline const T *find_model_pipeline_cache_value(const model_db *db, const model_pipeline_cache_key &key)
    {
        const auto *entry = find_model_pipeline_cache_entry(db, key);
        return entry && entry->data && entry->size == sizeof(T) ? static_cast<const T *>(entry->data) : nullptr;
    }

    template <class T>
    inline void store_model_pipeline_cache_value(model_db *db, const model_pipeline_cache_key &key, const T &value)
    {
        if (!model_pipeline_cache_active(db) || find_model_pipeline_cache_entry(db, key)) return;
        auto *data = acul::alloc<T>(value);
        if (!data) return;
        db->_pipeline_cache_entries.push_back(model_pipeline_cache_entry{
            key,
            data,
            sizeof(T),
            [](void *ptr) { acul::release(static_cast<T *>(ptr)); },
        });
    }
    AUIK_EXPORT bool is_model_binding_valid(const model_binding &binding);
    AUIK_EXPORT bool is_model_field_access_valid(model_db *db, model_id model_id, const model_field_access &access);
    AUIK_EXPORT void *get_model_field_access_data(model_db *db, model_id model_id, const model_field_access &access);
    AUIK_EXPORT const void *get_model_field_access_data(const model_db *db, model_id model_id,
                                                        const model_field_access &access);
    AUIK_EXPORT bool write_model_field_access(model_db *db, model_id model_id, const model_field_access &access,
                                              const void *src);
    AUIK_EXPORT model_field *resolve_model_field(model_db *db, model_id model_id, const model_field_access &access);
    AUIK_EXPORT const model_field *resolve_model_field(const model_db *db, model_id model_id,
                                                       const model_field_access &access);
    AUIK_EXPORT bool process_model_field_access(model_db *db, model_id model_id, const model_field_access &access,
                                                void *dst);
    AUIK_EXPORT bool process_model_field_access_reverse(model_db *db, model_id model_id,
                                                        const model_field_access &access, const void *src);

    template <class T>
    inline model_value_field<T> *get_model_value_field(model_db *db, model_id model_id,
                                                       const model_field_access &access)
    {
        auto *field = resolve_model_field(db, model_id, access);
        return field ? static_cast<model_value_field<T> *>(field) : nullptr;
    }

    template <class T>
    inline const model_value_field<T> *get_model_value_field(const model_db *db, model_id model_id,
                                                             const model_field_access &access)
    {
        const auto *field = resolve_model_field(db, model_id, access);
        return field ? static_cast<const model_value_field<T> *>(field) : nullptr;
    }

    template <class T>
    inline const T *get_model_field_access_value(const model_db *db, model_id model_id,
                                                 const model_field_access &access)
    {
        const auto *field = resolve_model_field(db, model_id, access);
        return field ? field->template as<T>() : nullptr;
    }

    template <class T, class U>
    inline bool write_model_field_access_value(model_db *db, model_id model_id, const model_field_access &access,
                                               U &&value)
    {
        if (access.pipeline)
        {
            T next(acul::forward<U>(value));
            return process_model_field_access_reverse(db, model_id, access, &next);
        }
        auto *field = get_model_value_field<T>(db, model_id, access);
        if (!field) return false;
        field->value = T(acul::forward<U>(value));
        return true;
    }

    template <class T, class U>
    inline bool set_model_field_access_value(model_db *db, model_id model_id, const model_field_access &access,
                                             U &&value)
    {
        if (!write_model_field_access_value<T>(db, model_id, access, acul::forward<U>(value))) return false;
        if (auto *field = resolve_model_field(db, model_id, access)) dispatch_model_field(*field);
        return true;
    }

    AUIK_EXPORT model_record_id first_model_record_id(model_db *db, model_id model_id);
    AUIK_EXPORT bool default_access_model_binding_field(model_binding *binding, model_record_id record_id,
                                                        model_field_id field_id, model_field_access *out);
    AUIK_EXPORT bool access_model_binding_field(model_binding &binding, model_record_id record_id,
                                                model_field_id field_id, model_field_access &out);
    AUIK_EXPORT bool access_model_binding_field(model_binding &binding, model_field_access &out);
    AUIK_EXPORT void dispatch_model_field(model_field &field);
    AUIK_EXPORT bool process_model_pipeline(model_db *db, model_pipeline_node *pipeline, const void *src, void *dst);
    AUIK_EXPORT bool process_model_pipeline_reverse(model_db *db, model_pipeline_node *pipeline, const void *src,
                                                    void *dst);

    template <class T>
    inline bool read_model_field_access_value(model_db *db, model_id model_id, const model_field_access &access, T &out)
    {
        if (access.pipeline)
        {
            const model_pipeline_cache_key key{model_id, access.record_id, access.field_id, access.pipeline->id};
            if (access.pipeline->id != 0u)
                if (const auto *cached = find_model_pipeline_cache_value<T>(db, key))
                {
                    out = *cached;
                    return true;
                }
            if (!process_model_field_access(db, model_id, access, &out)) return false;
            if (access.pipeline->id != 0u) store_model_pipeline_cache_value(db, key, out);
            return true;
        }
        const auto *value = get_model_field_access_value<T>(db, model_id, access);
        if (!value) return false;
        out = *value;
        return true;
    }

    template <class T>
    inline bool read_model_binding_value(model_binding &binding, model_record_id record_id, model_field_id field_id,
                                         T &out)
    {
        model_field_access access{};
        return access_model_binding_field(binding, record_id, field_id, access) &&
               read_model_field_access_value(binding.db, binding.model_id, access, out);
    }

    template <class T>
    inline bool read_model_binding_value(model_binding &binding, T &out)
    {
        model_field_access access{};
        return access_model_binding_field(binding, access) &&
               read_model_field_access_value(binding.db, binding.model_id, access, out);
    }

    template <class T, class U>
    inline bool set_model_binding_value(model_binding &binding, model_record_id record_id, model_field_id field_id,
                                        U &&value)
    {
        model_field_access access{};
        return access_model_binding_field(binding, record_id, field_id, access) &&
               set_model_field_access_value<T>(binding.db, binding.model_id, access, acul::forward<U>(value));
    }

    template <class T, class U>
    inline bool set_model_binding_value(model_binding &binding, U &&value)
    {
        model_field_access access{};
        return access_model_binding_field(binding, access) &&
               set_model_field_access_value<T>(binding.db, binding.model_id, access, acul::forward<U>(value));
    }

    inline model_binding *make_model_binding(model_id model_id)
    {
        auto *binding = acul::alloc<model_binding>();
        binding->model_id = model_id;
        binding->access_field = default_access_model_binding_field;
        return binding;
    }

    inline model_binding *make_model_binding(model_id model_id, model_record_id record_id, model_field_id field_id,
                                             model_pipeline_node *pipeline = nullptr)
    {
        auto *binding = make_model_binding(model_id);
        binding->default_access = {record_id, field_id, pipeline};
        return binding;
    }

    inline model_binding *make_value_model_binding(model_id model_id, model_field_id field_id = 1u,
                                                   model_record_id record_id = AUIK_MODEL_RECORD_ID_INVALID,
                                                   model_pipeline_node *pipeline = nullptr)
    {
        return make_model_binding(model_id, record_id, field_id, pipeline);
    }

    AUIK_EXPORT void attach_model_binding(model_binding &binding);

    template <class T>
    inline void erase_model_binding_ptr(acul::vector<T *> &items, T *value)
    {
        for (size_t i = 0; i < items.size();)
        {
            if (items[i] == value) items.erase(items.begin() + i);
            else ++i;
        }
    }

    AUIK_EXPORT void detach_model_binding(model_binding &binding);

    AUIK_EXPORT model_record_id *find_model_binding_record(model_binding &binding, model_record_id record_id);

    inline void bind_model_record(model_binding &binding, model_record_id record_id)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        binding.records.push_back(record_id);
    }

    AUIK_EXPORT void rebuild_model_binding_records(model_binding &binding);
    AUIK_EXPORT void default_dispatch_model_binding(model_binding *binding, const model_records_event &event);
    AUIK_EXPORT void default_dispatch_model_binding_field(model_binding *binding, model_record_id record_id,
                                                          model_field_id field_id);
    AUIK_EXPORT void default_dispatch_model_binding_field_batch(model_binding *binding,
                                                                const model_field_change_batch &batch);

    inline void dispatch_model_binding(model_binding &binding, const model_records_event &event)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        if (binding.on_dispatch) binding.on_dispatch(&binding, event);
        else default_dispatch_model_binding(&binding, event);
    }

    inline void dispatch_model_binding_field(model_binding &binding, model_record_id record_id, model_field_id field_id)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        if (binding.on_field_dispatch) binding.on_field_dispatch(&binding, record_id, field_id);
        else default_dispatch_model_binding_field(&binding, record_id, field_id);
    }

    inline void dispatch_model_binding_field_batch(model_binding &binding, const model_field_change_batch &batch)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        if (!batch) return;
        if (binding.on_field_batch_dispatch) binding.on_field_batch_dispatch(&binding, batch);
        else if (binding.on_field_dispatch)
            for (const auto &change : batch) binding.on_field_dispatch(&binding, change.record_id, change.field_id);
        else default_dispatch_model_binding_field_batch(&binding, batch);
    }

    inline void model::dispatch_records(const model_records_event &event)
    {
        for (auto *binding : bindings)
            if (binding) dispatch_model_binding(*binding, event);
    }

    AUIK_EXPORT model_record *append_model_record(model_db *db, model_id model_id, model_record record);
    AUIK_EXPORT bool erase_model_record(model_db *db, model_id model_id, model_record_id record_id,
                                        bool release_fields = false);
    AUIK_EXPORT bool move_model_record(model_db *db, model_id model_id, model_record_id record_id, u32 to_index);
    AUIK_EXPORT void reset_model_records(model_db *db, model_id model_id);
    AUIK_EXPORT bool process_model_pipeline_batch(model_db *db, model_pipeline_node *pipeline, const void *src,
                                                  u32 src_stride, void *dst, u32 dst_stride, u32 count);
    AUIK_EXPORT bool process_model_binding_field_batch(model_binding &binding, model_field_id field_id,
                                                       model_pipeline_node *pipeline, void *dst, u32 dst_stride);
} // namespace auik
