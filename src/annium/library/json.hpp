//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "sonia/utility/invocation/invocable_registry.hpp"

namespace annium {

using namespace sonia;

// The native side of the json library (bootstrap.ann's json::* functions, through the host's
// `__json` property, as std_object is behind `std`).
class json_library
    : public invocation::invocable
    , public invocation::registrar<json_library, invocation::invocable>
{
    using registrar_base_t = invocation::registrar<json_library, invocation::invocable>;
    using registrar_type = registrar_base_t::registrar_type;
    friend registrar_base_t;

    static void do_registration(registrar_type&);

public:
    json_library() = default;

    blob_result escape(string_view text) const; // the inside of a JSON string literal
    blob_result quote(string_view text) const;  // a JSON string literal: escape() in quotes
};

}
