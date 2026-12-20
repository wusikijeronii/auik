#pragma once
#include <auik/detail/context.hpp>

namespace auik
{
    using transfer_data = detail::transfer_data;

    inline acul::vector<u64> clipboard_offer()
    {
        auto *ctx = detail::get_context().window_ctx;
        return ctx && ctx->clipboard_offer ? ctx->clipboard_offer(ctx) : acul::vector<u64>{};
    }

    inline bool read_clipboard(u64 type, acul::string &bytes)
    {
        auto *ctx = detail::get_context().window_ctx;
        return ctx && ctx->read_clipboard && ctx->read_clipboard(ctx, type, bytes);
    }

    inline bool write_clipboard(acul::span<const transfer_data> data)
    {
        auto *ctx = detail::get_context().window_ctx;
        return ctx && ctx->write_clipboard && ctx->write_clipboard(ctx, data);
    }
}
