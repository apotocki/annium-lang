//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "json.hpp"

#include <iterator>

#include "sonia/utility/parsers/utility.hpp"

namespace annium {

void json_library::do_registration(registrar_type& mr)
{
    mr.register_method<&json_library::escape>("escape"sv);
    mr.register_method<&json_library::quote>("quote"sv);
}

namespace {

blob_result owned_string_result(std::string const& s)
{
    smart_blob r{ string_blob_result(s) };
    r.allocate();
    return r.detach();
}

}

blob_result json_library::escape(string_view text) const
{
    std::string result;
    result.reserve(text.size());
    parsers::escape_json_string(text.begin(), text.end(), std::back_inserter(result));
    return owned_string_result(result);
}

blob_result json_library::quote(string_view text) const
{
    std::string result;
    result.reserve(text.size() + 2);
    result.push_back('"');
    parsers::escape_json_string(text.begin(), text.end(), std::back_inserter(result));
    result.push_back('"');
    return owned_string_result(result);
}

}
