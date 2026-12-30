#pragma once

#include <acul/memory/unique_ptr.hpp>
#include <auik/widgets/widget.hpp>

namespace acul
{
    template <> inline bin_stream &bin_stream::read(unique_ptr<auik::widget> &value)
    {
        auik::widget *widget = nullptr;
        read(widget);
        value.reset(widget);
        return *this;
    }
} // namespace acul

namespace auik::detail
{
    struct widget_common_data
    {
        u32 id = 0u;
        u16 widget_flags = 0u;
        u16 forward_to_parent = 0u;
        amal::rect bounds{};
        amal::vec2 inline_size = AUIK_SIZE_INHERIT;
    };

    struct localized_string_data
    {
        acul::string text;
        bool translated = false;
    };

    inline void write_localized_string(acul::bin_stream &stream, const acul::string &text, bool translated)
    {
        stream.write(text).write(translated);
    }

    inline localized_string_data read_localized_string(acul::bin_stream &stream)
    {
        localized_string_data out{};
        stream.read(out.text).read(out.translated);
        return out;
    }

    inline void write_widget_common_data(acul::bin_stream &stream, const widget &widget)
    {
        stream.write(widget.id())
            .write(static_cast<u16>(widget.widget_flags))
            .write(static_cast<u16>(widget.forward_to_parent))
            .write(widget.bounds().offset)
            .write(widget.bounds().size)
            .write(widget.inline_size());
    }

    inline widget_common_data read_widget_common_data(acul::bin_stream &stream)
    {
        widget_common_data out{};
        stream.read(out.id)
            .read(out.widget_flags)
            .read(out.forward_to_parent)
            .read(out.bounds.offset)
            .read(out.bounds.size)
            .read(out.inline_size);
        return out;
    }

    inline void apply_widget_common_data(class widget *widget, const widget_common_data &common)
    {
        widget->widget_flags = widget_flags(common.widget_flags);
        widget->forward_to_parent = event_flags(common.forward_to_parent);
        widget->set_size(common.inline_size);
        widget->set_position(common.bounds.offset);
        widget->set_layout_size(common.bounds.size);
    }
} // namespace auik::detail
