#pragma once
#include <auik/pipelines.hpp>

namespace auik::detail
{
    using stream_sync_state = shared_buffer_sync_state;

    inline void mark_stream_frame_synced(draw_stream *stream, u32 frame_id)
    {
        if (!stream || !stream->runtime_data) return;
        auto *state = static_cast<stream_sync_state *>(stream->runtime_data);
        if (!state->buffer_versions) return;
        state->buffer_versions[frame_id] = state->master_version;
    }
} // namespace auik::detail
