#pragma once

#include <acul/string/string.hpp>
#include <auik/symbol_export.h>

namespace auik
{
    struct string_view
    {
        const char *str = "";
        bool translated = false;

        string_view() = default;
        string_view(const char *value) : str(value ? value : ""), translated(false) {}
        string_view(const char *value, bool translated) : str(value ? value : ""), translated(translated) {}
        string_view(const acul::string &value) : str(value.c_str()), translated(false) {}
    };

    constexpr inline string_view tr(const char *literal) { return {literal, true}; }
    AUIK_EXPORT acul::string translate_string(const string_view &value);
} // namespace auik
