//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "sonia/utility/invocation/invocable_registry.hpp"

namespace annium {

using namespace sonia;

class std_object 
    : public invocation::invocable
    , public invocation::registrar<std_object, invocation::invocable>
{
    using registrar_base_t = invocation::registrar<std_object, invocation::invocable>;
    using registrar_type = registrar_base_t::registrar_type;
    friend registrar_base_t;

    static void do_registration(registrar_type&);

public:
    std_object() = default;

    // numers
    blob_result to_integer(string_view);

    // strings
    bool starts_with(string_view target, string_view prefix) const;
    bool ends_with(string_view target, string_view suffix) const;
    blob_result to_lower(string_view target) const; // ASCII letters only
    string_view substring(string_view target, uint32_t start, int32_t length = -1) const;
    string_view trim_start(string_view target, string_view chars) const;
    string_view trim_end(string_view target, string_view chars) const;
    int64_t find(string_view target, string_view needle, uint64_t from = 0) const; // byte offset, -1 if absent
    bool contains(string_view target, string_view needle) const;
    blob_result replace(string_view target, string_view from, string_view to) const; // all occurrences

    // encodings: a string (UTF-8) <-> its bytes in a named encoding
    blob_result encode(string_view text, string_view encoding, bool replace) const; // -> [u8]
    blob_result decode(std::span<const uint8_t> bytes, string_view encoding, bool replace) const; // -> string

    // regex
    blob_result regex_object(string_view pattern);
    blob_result regex_search(string_view target, smart_blob re);

    blob_result clone_value(blob_result val);
};

}
