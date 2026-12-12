#include <acul/cstring.hpp>
#include <acul/utility.hpp>
#include <auik/model.hpp>
#include <acul/assert.hpp>

namespace auik
{
    static void clear_model_pipeline_cache(model_db *db);

    AUIK_EXPORT model_field *find_model_field(model_record &record, model_field_id field_id)
    {
        for (auto *field : record.fields)
            if (field && field->id == field_id) return field;
        return nullptr;
    }

    AUIK_EXPORT const model_field *find_model_field(const model_record &record, model_field_id field_id)
    {
        for (const auto *field : record.fields)
            if (field && field->id == field_id) return field;
        return nullptr;
    }

    AUIK_EXPORT bool model::write_field(model_record_id record_id, model_field_id field_id, const void *src)
    {
        auto *record = find_record(record_id);
        auto *field = record ? find_model_field(*record, field_id) : nullptr;
        void *dst = field ? field->data() : nullptr;
        const u32 byte_size = field ? field->size() : 0u;
        if (!dst || !src || byte_size == 0u) return false;
        acul::memcpy(dst, src, byte_size);
        return true;
    }

    AUIK_EXPORT model_record_id make_generated_model_record_id(model_record &record)
    {
        if (record.id != AUIK_MODEL_RECORD_ID_INVALID) return record.id;
        static acul::id_gen gen{};
        model_record_id id = AUIK_MODEL_RECORD_ID_INVALID;
        while (id == AUIK_MODEL_RECORD_ID_INVALID) id = gen();
        return id;
    }

    AUIK_EXPORT void release_model_record_fields(model_record &record)
    {
        for (auto *field : record)
            if (field) field->release();
        record.fields.clear();
    }

    static void rebuild_model_record_indices(model &model)
    {
        model.record_indices.clear();
        for (u32 index = 0u; index < model.records.size(); ++index)
        {
            const model_record_id record_id = model.records[index].id;
            if (record_id == AUIK_MODEL_RECORD_ID_INVALID) continue;
            model.record_indices.emplace(record_id, index);
        }
    }

    AUIK_EXPORT bool register_model(model_db *db, model_id id, model model, PFN_destroy_model destroy)
    {
        if (!db || id == 0u || find_model(db, id)) return false;
        rebuild_model_record_indices(model);
        db->models.emplace(id, model_db::model_entry{id, acul::move(model), destroy});
        db->synced = false;
        return true;
    }

    AUIK_EXPORT bool unregister_model(model_db *db, model_id id)
    {
        if (!db) return false;
        const auto it = db->models.find(id);
        if (it == db->models.end()) return false;
        if (it->second.destroy) it->second.destroy(&it->second.model);
        db->models.erase(it);
        db->synced = false;
        return true;
    }

    AUIK_EXPORT bool register_model_pipeline(model_db *db, u64 id, model_pipeline_node *pipeline,
                                             PFN_destroy_model_pipeline destroy)
    {
        if (!db || id == 0u || !pipeline || find_model_pipeline(db, id)) return false;
        pipeline->id = id;
        db->pipelines.emplace(id, model_db::pipeline_entry{id, pipeline, destroy});
        db->synced = false;
        return true;
    }

    AUIK_EXPORT void destroy_model_fields(model *model)
    {
        if (!model) return;
        for (auto &record : *model)
            for (auto *field : record)
                if (field) field->release();
    }

    AUIK_EXPORT model_id make_generated_model_id()
    {
        static acul::id_gen gen{};
        model_id id = 0u;
        while (id == 0u) id = gen();
        return id;
    }

    AUIK_EXPORT u32 get_model_pipeline_intermediate_stride(model_pipeline_node *pipeline)
    {
        u32 stride = 0u;
        for (model_pipeline_node *node = pipeline; node; node = node->next)
        {
            if (node->next) stride = stride > node->dst_size ? stride : node->dst_size;
            if (node != pipeline) stride = stride > node->src_size ? stride : node->src_size;
        }
        return stride;
    }

    AUIK_EXPORT void sync_model_db(model_db *db)
    {
        if (!db) return;
        db->synced = false;

        u32 max_count = 1u;
        for (auto &entry : db->models)
        {
            rebuild_model_record_indices(entry.second.model);
            max_count = max_count > entry.second.model.record_count() ? max_count : entry.second.model.record_count();
        }

        u32 max_stride = 0u;
        for (const auto &entry : db->pipelines)
            max_stride = max_stride > get_model_pipeline_intermediate_stride(entry.second.pipeline)
                             ? max_stride
                             : get_model_pipeline_intermediate_stride(entry.second.pipeline);

        db->_pipeline_allocation_input_stride = max_stride;
        db->_pipeline_allocation_count = max_count;
        const u32 required = max_stride * max_count * 2u;
        if (db->_pipeline_allocation_pool.size() < required) db->_pipeline_allocation_pool.resize(required);
        db->synced = true;
    }

    AUIK_EXPORT void model_db::clear()
    {
        for (auto *binding : _bindings)
        {
            if (!binding) continue;
            detach_model_binding(*binding);
            acul::release(binding);
        }
        _bindings.clear();
        for (auto &entry : pipelines)
            if (entry.second.destroy) entry.second.destroy(entry.second.pipeline);
        pipelines.clear();

        for (auto &entry : models)
            if (entry.second.destroy) entry.second.destroy(&entry.second.model);
        models.clear();

        _pipeline_allocation_pool.clear();
        clear_model_pipeline_cache(this);
        _pipeline_allocation_input_stride = 0u;
        _pipeline_allocation_count = 0u;
        _pipeline_cache_scope_depth = 0u;
        synced = false;
    }

    AUIK_EXPORT void clear_model_db(model_db *db)
    {
        if (db) db->clear();
    }

    AUIK_EXPORT bool model_pipeline_cache_active(const model_db *db)
    {
        return db && db->_pipeline_cache_scope_depth != 0u;
    }

    static void clear_model_pipeline_cache(model_db *db)
    {
        if (!db) return;
        for (auto &entry : db->_pipeline_cache_entries)
            if (entry.destroy) entry.destroy(entry.data);
        db->_pipeline_cache_entries.clear();
    }

    AUIK_EXPORT void begin_model_pipeline_cache(model_db *db)
    {
        if (!db) return;
        if (db->_pipeline_cache_scope_depth++ == 0u) clear_model_pipeline_cache(db);
    }

    AUIK_EXPORT void end_model_pipeline_cache(model_db *db)
    {
        if (!db || db->_pipeline_cache_scope_depth == 0u) return;
        if (--db->_pipeline_cache_scope_depth == 0u) clear_model_pipeline_cache(db);
    }

    AUIK_EXPORT const model_pipeline_cache_entry *find_model_pipeline_cache_entry(const model_db *db,
                                                                               const model_pipeline_cache_key &key)
    {
        if (!model_pipeline_cache_active(db)) return nullptr;
        for (const auto &entry : db->_pipeline_cache_entries)
            if (entry.key == key) return &entry;
        return nullptr;
    }

    AUIK_EXPORT bool is_model_binding_valid(const model_binding &binding)
    {
        return binding.db && binding.db->synced && find_model(binding.db, binding.model_id) != nullptr;
    }

    AUIK_EXPORT bool is_model_field_access_valid(model_db *db, model_id model_id, const model_field_access &access)
    {
        return db && db->synced && find_model(db, model_id) && access.record_id != AUIK_MODEL_RECORD_ID_INVALID &&
               access.field_id != AUIK_MODEL_FIELD_ID_INVALID;
    }

    static void erase_model_field_model_binding(acul::vector<model_field_model_binding> &items, struct model_binding *binding,
                                                model_record_id record_id)
    {
        for (size_t i = 0; i < items.size();)
        {
            if (items[i].binding == binding && items[i].record_id == record_id) items.erase(items.begin() + i);
            else ++i;
        }
    }

    static void attach_model_binding_record_fields(model_binding &binding, model_record_id record_id)
    {
        if (!binding.db || !binding.db->synced || record_id == AUIK_MODEL_RECORD_ID_INVALID) return;
        auto *model = find_model(binding.db, binding.model_id);
        auto *record = model ? model->find_record(record_id) : nullptr;
        if (!record) return;
        for (auto *field : *record)
            if (field) field->model_bindings.push_back(model_field_model_binding{&binding, record_id});
    }

    static void attach_model_binding_default_access(model_binding &binding)
    {
        if (!binding.db || !binding.db->synced) return;
        model_field_access access{};
        if (!access_model_binding_field(binding, access)) return;
        auto *field = resolve_model_field(binding.db, binding.model_id, access);
        if (field) field->model_bindings.push_back(model_field_model_binding{&binding, access.record_id});
    }

    static void detach_model_binding_default_access(model_binding &binding)
    {
        if (!binding.db || !binding.db->synced) return;
        model_field_access access{};
        if (!access_model_binding_field(binding, access)) return;
        auto *field = resolve_model_field(binding.db, binding.model_id, access);
        if (field) erase_model_field_model_binding(field->model_bindings, &binding, access.record_id);
    }

    static void detach_model_binding_record_fields(model_binding &binding, model_record_id record_id)
    {
        if (!binding.db || !binding.db->synced || record_id == AUIK_MODEL_RECORD_ID_INVALID) return;
        auto *model = find_model(binding.db, binding.model_id);
        auto *record = model ? model->find_record(record_id) : nullptr;
        if (!record) return;
        for (auto *field : *record)
            if (field) erase_model_field_model_binding(field->model_bindings, &binding, record_id);
    }

    static void detach_model_binding_fields(model_binding &binding)
    {
        if (!binding.db || !binding.db->synced) return;
        detach_model_binding_default_access(binding);
        const auto records = binding.records;
        for (model_record_id record_id : records) detach_model_binding_record_fields(binding, record_id);
    }

    AUIK_EXPORT void *get_model_field_access_data(model_db *db, model_id model_id, const model_field_access &access)
    {
        ACUL_ENSURE(db && db->synced, nullptr);
        auto *model = is_model_field_access_valid(db, model_id, access) ? find_model(db, model_id) : nullptr;
        return model ? model->field_data(access.record_id, access.field_id) : nullptr;
    }

    AUIK_EXPORT const void *get_model_field_access_data(const model_db *db, model_id model_id,
                                                        const model_field_access &access)
    {
        ACUL_ENSURE(db && db->synced, nullptr);
        const auto *model = is_model_field_access_valid(const_cast<model_db *>(db), model_id, access)
                                ? find_const_model(db, model_id)
                                : nullptr;
        return model ? model->field_data(access.record_id, access.field_id) : nullptr;
    }

    AUIK_EXPORT bool write_model_field_access(model_db *db, model_id model_id, const model_field_access &access,
                                              const void *src)
    {
        ACUL_ENSURE(db && db->synced, false);
        auto *model = is_model_field_access_valid(db, model_id, access) ? find_model(db, model_id) : nullptr;
        return model && model->write_field(access.record_id, access.field_id, src);
    }

    AUIK_EXPORT model_field *resolve_model_field(model_db *db, model_id model_id, const model_field_access &access)
    {
        ACUL_ENSURE(db && db->synced, nullptr);
        auto *model = is_model_field_access_valid(db, model_id, access) ? find_model(db, model_id) : nullptr;
        auto *record = model ? model->find_record(access.record_id) : nullptr;
        return record ? find_model_field(*record, access.field_id) : nullptr;
    }

    AUIK_EXPORT const model_field *resolve_model_field(const model_db *db, model_id model_id,
                                                      const model_field_access &access)
    {
        ACUL_ENSURE(db && db->synced, nullptr);
        const auto *model = is_model_field_access_valid(const_cast<model_db *>(db), model_id, access)
                                ? find_const_model(db, model_id)
                                : nullptr;
        const auto *record = model ? model->find_record(access.record_id) : nullptr;
        return record ? find_model_field(*record, access.field_id) : nullptr;
    }

    AUIK_EXPORT model_record_id first_model_record_id(model_db *db, model_id model_id)
    {
        auto *model = find_model(db, model_id);
        return model && model->record_count() != 0u ? model->record_id_at(0) : AUIK_MODEL_RECORD_ID_INVALID;
    }

    AUIK_EXPORT bool default_access_model_binding_field(model_binding *binding, model_record_id record_id,
                                                        model_field_id field_id, model_field_access *out)
    {
        if (!binding || !out || !is_model_binding_valid(*binding)) return false;

        auto *access =
            binding->access_data ? static_cast<model_field_access *>(binding->access_data) : &binding->default_access;
        if (record_id == AUIK_MODEL_RECORD_ID_INVALID) record_id = access->record_id;
        if (field_id == AUIK_MODEL_FIELD_ID_INVALID) field_id = access->field_id;
        if (record_id == AUIK_MODEL_RECORD_ID_INVALID || field_id == AUIK_MODEL_FIELD_ID_INVALID) return false;
        *out = model_field_access{record_id, field_id, access->pipeline};
        return resolve_model_field(binding->db, binding->model_id, *out) != nullptr;
    }

    AUIK_EXPORT bool access_model_binding_field(model_binding &binding, model_record_id record_id, model_field_id field_id,
                                                model_field_access &out)
    {
        ACUL_ENSURE(binding.db && binding.db->synced, false);
        if (binding.access_field) return binding.access_field(&binding, record_id, field_id, &out);
        return default_access_model_binding_field(&binding, record_id, field_id, &out);
    }

    AUIK_EXPORT bool access_model_binding_field(model_binding &binding, model_field_access &out)
    {
        return access_model_binding_field(binding, AUIK_MODEL_RECORD_ID_INVALID, AUIK_MODEL_FIELD_ID_INVALID, out);
    }

    AUIK_EXPORT void dispatch_model_field(model_field &field)
    {
        for (auto it = field.model_bindings_begin(); it != field.model_bindings_end(); ++it)
            if (it->binding) begin_model_pipeline_cache(it->binding->db);

        for (auto it = field.model_bindings_begin(); it != field.model_bindings_end(); ++it)
            if (it->binding) dispatch_model_binding_field(*it->binding, it->record_id, field.id);

        for (auto it = field.model_bindings_begin(); it != field.model_bindings_end(); ++it)
            if (it->binding) end_model_pipeline_cache(it->binding->db);
    }

    AUIK_EXPORT bool process_model_pipeline(model_db *db, model_pipeline_node *pipeline, const void *src, void *dst)
    {
        ACUL_ASSERT(db && db->synced);
        if (!db || !db->synced || !pipeline || !src || !dst) return false;

        const void *current_src = src;
        u32 scratch_index = 0u;
        for (model_pipeline_node *node = pipeline; node; node = node->next)
        {
            if (!node->process) return false;
            const bool last = node->next == nullptr;
            void *current_dst = dst;
            if (!last)
            {
                if (!node->dst_size || node->dst_size > db->_pipeline_allocation_input_stride) return false;
                const u32 offset = db->_pipeline_allocation_input_stride * scratch_index;
                current_dst = db->_pipeline_allocation_pool.data() + offset;
            }
            if (!node->process(node->data, current_src, current_dst)) return false;
            current_src = current_dst;
            scratch_index = 1u - scratch_index;
        }
        return true;
    }

    AUIK_EXPORT bool process_model_pipeline_reverse(model_db *db, model_pipeline_node *pipeline, const void *src,
                                                    void *dst)
    {
        ACUL_ASSERT(db && db->synced);
        if (!db || !db->synced || !pipeline || !src || !dst) return false;

        acul::vector<model_pipeline_node *> nodes;
        for (model_pipeline_node *node = pipeline; node; node = node->next) nodes.push_back(node);
        if (nodes.empty()) return false;

        const void *current_src = src;
        u32 scratch_index = 0u;
        for (u32 i = static_cast<u32>(nodes.size()); i-- > 0u;)
        {
            model_pipeline_node *node = nodes[i];
            if (!node->process_reverse) return false;
            const bool last = i == 0u;
            void *current_dst = dst;
            if (!last)
            {
                if (!node->src_size || node->src_size > db->_pipeline_allocation_input_stride) return false;
                const u32 offset = db->_pipeline_allocation_input_stride * scratch_index;
                current_dst = db->_pipeline_allocation_pool.data() + offset;
            }
            if (!node->process_reverse(node->data, current_src, current_dst)) return false;
            current_src = current_dst;
            scratch_index = 1u - scratch_index;
        }
        return true;
    }

    AUIK_EXPORT bool process_model_field_access(model_db *db, model_id model_id, const model_field_access &access,
                                                void *dst)
    {
        auto *field = resolve_model_field(db, model_id, access);
        const void *src = field ? field->data() : nullptr;
        if (!src || !dst) return false;

        return process_model_pipeline(db, access.pipeline, src, dst);
    }

    AUIK_EXPORT bool process_model_field_access_reverse(model_db *db, model_id model_id, const model_field_access &access,
                                                        const void *src)
    {
        void *dst = get_model_field_access_data(db, model_id, access);
        return dst && process_model_pipeline_reverse(db, access.pipeline, src, dst);
    }

    AUIK_EXPORT model_record_id *find_model_binding_record(model_binding &binding, model_record_id record_id)
    {
        ACUL_ENSURE(binding.db && binding.db->synced, nullptr);
        for (auto &record : binding.records)
            if (record == record_id) return &record;
        return nullptr;
    }

    AUIK_EXPORT void attach_model_binding(model_binding &binding)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        auto *model = find_model(binding.db, binding.model_id);
        if (!model) return;
        erase_model_binding_ptr(model->bindings, &binding);
        model->bindings.push_back(&binding);
        attach_model_binding_default_access(binding);
        for (model_record_id record_id : binding.records) attach_model_binding_record_fields(binding, record_id);
    }

    AUIK_EXPORT void detach_model_binding(model_binding &binding)
    {
        if (!binding.db || !binding.db->synced) return;
        detach_model_binding_fields(binding);
        if (auto *model = find_model(binding.db, binding.model_id)) erase_model_binding_ptr(model->bindings, &binding);
    }

    AUIK_EXPORT bool model_db::register_binding(struct model_binding *binding)
    {
        if (!binding || binding->db || !find_model(this, binding->model_id)) return false;
        for (auto *registered : _bindings)
            if (registered == binding) return false;

        if (!synced) sync_model_db(this);
        if (binding->default_access.record_id == AUIK_MODEL_RECORD_ID_INVALID &&
            binding->default_access.field_id != AUIK_MODEL_FIELD_ID_INVALID)
            binding->default_access.record_id = first_model_record_id(this, binding->model_id);

        binding->db = this;
        _bindings.push_back(binding);
        attach_model_binding(*binding);

        if (binding->default_access.field_id != AUIK_MODEL_FIELD_ID_INVALID)
            dispatch_model_binding_field(*binding, binding->default_access.record_id, binding->default_access.field_id);
        return true;
    }

    AUIK_EXPORT bool model_db::unregister_binding(struct model_binding *binding)
    {
        if (!binding || binding->db != this) return false;
        for (size_t index = 0; index < _bindings.size(); ++index)
        {
            if (_bindings[index] != binding) continue;
            detach_model_binding(*binding);
            binding->db = nullptr;
            _bindings.erase(_bindings.begin() + index);
            acul::release(binding);
            return true;
        }
        return false;
    }

    AUIK_EXPORT void rebuild_model_binding_records(model_binding &binding)
    {
        ACUL_ENSURE(binding.db && binding.db->synced);
        detach_model_binding_fields(binding);
        binding.records.clear();
        auto *model = find_model(binding.db, binding.model_id);
        if (!model) return;
        const u32 count = model->record_count();
        binding.records.reserve(count);
        for (u32 index = 0; index < count; ++index)
        {
            const model_record_id record_id = model->record_id_at(index);
            if (record_id == AUIK_MODEL_RECORD_ID_INVALID) continue;
            binding.records.push_back(record_id);
            attach_model_binding_record_fields(binding, record_id);
        }
    }

    AUIK_EXPORT void default_dispatch_model_binding(model_binding *binding, const model_records_event &event)
    {
        ACUL_ENSURE(binding && binding->db && binding->db->synced);
        switch (event.op)
        {
            case model_records_op::create:
                if (event.record_id != AUIK_MODEL_RECORD_ID_INVALID &&
                    !find_model_binding_record(*binding, event.record_id))
                {
                    const u32 insert_index = event.to_index <= binding->records.size()
                                                 ? event.to_index
                                                 : static_cast<u32>(binding->records.size());
                    binding->records.insert(binding->records.begin() + insert_index, event.record_id);
                    attach_model_binding_record_fields(*binding, event.record_id);
                }
                break;
            case model_records_op::destroy:
                detach_model_binding_record_fields(*binding, event.record_id);
                if (auto *record = find_model_binding_record(*binding, event.record_id)) binding->records.erase(record);
                break;
            case model_records_op::move:
            case model_records_op::order:
            case model_records_op::reset:
                rebuild_model_binding_records(*binding);
                break;
        }
        if (binding->on_records) binding->on_records(event);
    }

    AUIK_EXPORT void default_dispatch_model_binding_field(model_binding *binding, model_record_id record_id,
                                                          model_field_id field_id)
    {
        ACUL_ENSURE(binding && binding->db && binding->db->synced);
        if (binding->on_field_change) binding->on_field_change(record_id, field_id);
        else if (binding->on_field_change_batch)
        {
            const model_field_change change{record_id, field_id};
            binding->on_field_change_batch(model_field_change_batch{&change, 1u});
        }
    }

    AUIK_EXPORT void default_dispatch_model_binding_field_batch(model_binding *binding,
                                                                const model_field_change_batch &batch)
    {
        ACUL_ENSURE(binding && binding->db && binding->db->synced);
        if (!batch) return;
        if (binding->on_field_change_batch)
        {
            binding->on_field_change_batch(batch);
            return;
        }
        if (binding->on_field_change)
            for (const auto &change : batch) binding->on_field_change(change.record_id, change.field_id);
    }

    AUIK_EXPORT model_record *append_model_record(model_db *db, model_id model_id, model_record record)
    {
        auto *model = find_model(db, model_id);
        if (!db || !model) return nullptr;
        const u32 index = model->record_count();
        auto &stored = model->add_record(acul::move(record));
        sync_model_db(db);
        model->dispatch_records(model_records_event{model_records_op::create, stored.id, index, index, 1u});
        return &stored;
    }

    AUIK_EXPORT bool erase_model_record(model_db *db, model_id model_id, model_record_id record_id, bool release_fields)
    {
        auto *model = find_model(db, model_id);
        if (!db || !model) return false;
        const u32 index = model->record_index(record_id);
        if (index == 0xFFFFFFFFu) return false;
        for (auto *binding : model->bindings)
            if (binding) detach_model_binding_record_fields(*binding, record_id);
        if (release_fields) release_model_record_fields(model->records[index]);
        model->records.erase(model->records.begin() + index);
        sync_model_db(db);
        model->dispatch_records(model_records_event{model_records_op::destroy, record_id, index, index, 1u});
        return true;
    }

    AUIK_EXPORT bool move_model_record(model_db *db, model_id model_id, model_record_id record_id, u32 to_index)
    {
        auto *model = find_model(db, model_id);
        if (!db || !model) return false;
        const u32 from_index = model->record_index(record_id);
        if (from_index == 0xFFFFFFFFu || from_index == to_index || to_index >= model->records.size()) return false;
        model_record record = acul::move(model->records[from_index]);
        model->records.erase(model->records.begin() + from_index);
        model->records.insert(model->records.begin() + to_index, acul::move(record));
        rebuild_model_record_indices(*model);
        model->dispatch_records(model_records_event{model_records_op::move, record_id, from_index, to_index, 1u});
        return true;
    }

    AUIK_EXPORT void reset_model_records(model_db *db, model_id model_id)
    {
        auto *model = find_model(db, model_id);
        if (!db || !model) return;
        sync_model_db(db);
        model->dispatch_records(model_records_event{model_records_op::reset});
    }

    AUIK_EXPORT bool process_model_pipeline_batch(model_db *db, model_pipeline_node *pipeline, const void *src,
                                                  u32 src_stride, void *dst, u32 dst_stride, u32 count)
    {
        ACUL_ASSERT(db && db->synced);
        if (!db || !db->synced || !pipeline || !src || src_stride == 0u || !dst || dst_stride == 0u || count == 0u)
            return false;
        if (count > db->_pipeline_allocation_count) return false;

        const void *current_src = src;
        u32 current_src_stride = src_stride;
        u32 scratch_index = 0u;
        for (model_pipeline_node *node = pipeline; node; node = node->next)
        {
            const bool last = node->next == nullptr;
            void *current_dst = dst;
            u32 current_dst_stride = dst_stride;
            if (!last)
            {
                if (!node->dst_size || node->dst_size > db->_pipeline_allocation_input_stride) return false;
                current_dst_stride = node->dst_size;
                const u32 offset = db->_pipeline_allocation_input_stride * count * scratch_index;
                current_dst = db->_pipeline_allocation_pool.data() + offset;
            }

            if (!node->process) return false;
            for (u32 i = 0; i < count; ++i)
            {
                const auto *item_src = static_cast<const u8 *>(current_src) + current_src_stride * i;
                auto *item_dst = static_cast<u8 *>(current_dst) + current_dst_stride * i;
                if (!node->process(node->data, item_src, item_dst)) return false;
            }

            current_src = current_dst;
            current_src_stride = current_dst_stride;
            scratch_index = 1u - scratch_index;
        }
        return true;
    }

    AUIK_EXPORT bool process_model_binding_field_batch(model_binding &binding, model_field_id field_id,
                                                       model_pipeline_node *pipeline, void *dst, u32 dst_stride)
    {
        ACUL_ENSURE(binding.db && binding.db->synced, false);
        auto *model = find_model(binding.db, binding.model_id);
        if (!model || !pipeline || !dst || dst_stride == 0u ||
            binding.records.empty())
            return false;

        if (binding.access_field == default_access_model_binding_field)
        {
            model_batch_data batch =
                model->field_data_batch(binding.records.data(), static_cast<u32>(binding.records.size()), field_id);
            if (batch.contiguous())
                return process_model_pipeline_batch(binding.db, pipeline, batch.data, batch.stride, dst, dst_stride,
                                                    batch.count);
        }

        for (u32 i = 0; i < binding.records.size(); ++i)
        {
            model_field_access access{};
            if (!access_model_binding_field(binding, binding.records[i], field_id, access)) return false;
            const void *src = get_model_field_access_data(binding.db, binding.model_id, access);
            if (!src) return false;
            auto *item_dst = static_cast<u8 *>(dst) + dst_stride * i;
            if (access.pipeline)
            {
                if (!process_model_field_access(binding.db, binding.model_id, access, item_dst)) return false;
                if (!process_model_pipeline(binding.db, pipeline, item_dst, item_dst)) return false;
            }
            else if (!process_model_pipeline(binding.db, pipeline, src, item_dst)) return false;
        }
        return true;
    }

} // namespace auik
