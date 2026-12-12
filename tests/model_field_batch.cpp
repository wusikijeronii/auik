#include <acul/io/fs/cstdio.hpp>
#include <auik/model.hpp>

void test_model_field_batch()
{
    auik::model_db db;
    db.synced = true;
    auik::model_binding binding;
    binding.db = &db;

    const auik::model_field_change changes[] = {{11u, 2u}, {12u, 2u}, {12u, 4u}};
    const auik::model_field_change_batch batch{changes, 3u};

    u32 batch_calls = 0u;
    binding.on_field_change_batch = [&batch_calls](const auik::model_field_change_batch &event) {
        ++batch_calls;
        ACUL_ASSERT(event.count == 3u);
        ACUL_ASSERT(event.changes[0].record_id == 11u && event.changes[0].field_id == 2u);
        ACUL_ASSERT(event.changes[2].record_id == 12u && event.changes[2].field_id == 4u);
    };
    auik::dispatch_model_binding_field_batch(binding, batch);
    ACUL_ASSERT(batch_calls == 1u);

    binding.on_field_change_batch = nullptr;
    u32 field_calls = 0u;
    binding.on_field_change = [&field_calls](auik::model_record_id, auik::model_field_id) { ++field_calls; };
    auik::dispatch_model_binding_field_batch(binding, batch);
    ACUL_ASSERT(field_calls == 3u);

    binding.on_field_change = nullptr;
    binding.on_field_change_batch = [&batch_calls](const auik::model_field_change_batch &event) {
        ++batch_calls;
        ACUL_ASSERT(event.count == 1u);
        ACUL_ASSERT(event.changes[0].record_id == 21u && event.changes[0].field_id == 5u);
    };
    auik::dispatch_model_binding_field(binding, 21u, 5u);
    ACUL_ASSERT(batch_calls == 2u);

    binding.db = nullptr;
    acul::puts("PASS: field batches dispatch once and retain single-field compatibility");
}
