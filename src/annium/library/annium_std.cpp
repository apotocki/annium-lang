//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "std.hpp"

#include <regex>

#include <numetron/basic_integer.hpp>

namespace annium {

void std_object::do_registration(registrar_type& mr)
{
    //mr.register_readonly_property("std", [](std_object const& self) -> blob_result {
    //    return smart_blob{ }.detach();
    //});
    mr.register_method<&std_object::to_integer>("to_integer"sv);

    mr.register_method<&std_object::regex_object>("regex_object"sv);
    mr.register_method<&std_object::regex_search>("regex_search"sv);
    mr.register_method<&std_object::clone_value>("clone"sv);

    mr.register_method<&std_object::starts_with>("starts_with"sv);
    mr.register_method<&std_object::ends_with>("ends_with"sv);
    mr.register_method<&std_object::to_lower>("to_lower"sv);
    mr.register_method<&std_object::substring>("substring"sv);
    mr.register_method<&std_object::trim_start>("trim_start"sv);
    mr.register_method<&std_object::trim_end>("trim_end"sv);
    mr.register_method<&std_object::find>("find"sv);
    mr.register_method<&std_object::contains>("contains"sv);
    mr.register_method<&std_object::replace>("replace"sv);
}

blob_result std_object::to_integer(string_view str)
{
    numetron::integer value{ str };
    smart_blob result = bigint_blob_result(value);
    return result.detach();
}

blob_result std_object::clone_value(blob_result val)
{
    // to do: real clone
    if (val.type == blob_type::string) {
        if (!val.need_unpin) {
            blob_result_allocate(&val);
        } else {
            blob_result_pin(&val);
        }
        return val;
        //if (!val.inplace_size && !val.need_unpin) // it's a reference, we need to return a new blob_result
    }
    return error_blob_result("Cannot clone the given value"sv);
}

bool std_object::starts_with(string_view target, string_view prefix) const
{
    return target.starts_with(prefix);
}

bool std_object::ends_with(string_view target, string_view suffix) const
{
    return target.ends_with(suffix);
}

// ASCII letters only (a file name's extension from an identifier: "MD5" -> "md5"); other bytes - UTF-8 too - as they are
blob_result std_object::to_lower(string_view target) const
{
    std::string result{ target };
    for (char& c : result) {
        if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    smart_blob r{ string_blob_result(result) };
    r.allocate();
    return r.detach();
}

string_view std_object::substring(string_view target, uint32_t start, int32_t length) const
{
    if (start >= target.size()) {
        return string_view{};
    } else if (length >= 0) {
        length = (std::min)(length, static_cast<int32_t>(target.size() - start));
    } else {
        length = (std::max)(static_cast<int32_t>(target.size() - start) + length, 0);
    }
    return target.substr(start, static_cast<size_t>(length));
}

// Drops leading characters that are in `chars` (a set, not a substring pattern -- same convention
// as e.g. Python's str.lstrip(chars)), stopping at the first (leftmost) character not in it. A
// non-owning view into `target`, same as substring above -- no allocation, callers needing an owned
// copy already get one at the .ann boundary (see prepared_call.cpp's non-consteval materialization
// comment near substring's own call sites).
string_view std_object::trim_start(string_view target, string_view chars) const
{
    size_t begin = 0;
    while (begin < target.size() && chars.find(target[begin]) != string_view::npos) {
        ++begin;
    }
    return target.substr(begin);
}

// Drops trailing characters that are in `chars` (a set, not a substring pattern -- same convention
// as e.g. Python's str.rstrip(chars)), stopping at the first (rightmost) character not in it. A
// non-owning view into `target`, same as substring above -- no allocation, callers needing an owned
// copy already get one at the .ann boundary (see prepared_call.cpp's non-consteval materialization
// comment near substring's own call sites).
string_view std_object::trim_end(string_view target, string_view chars) const
{
    size_t end = target.size();
    while (end > 0 && chars.find(target[end - 1]) != string_view::npos) {
        --end;
    }
    return target.substr(0, end);
}

// Byte offset of the first occurrence of `needle` at or after byte offset `from`, -1 when there is
// none. An empty needle is found at `from` itself (if `from` is within the string, its end included).
int64_t std_object::find(string_view target, string_view needle, uint64_t from) const
{
    if (from > target.size()) return -1;
    size_t pos = target.find(needle, static_cast<size_t>(from));
    return pos == string_view::npos ? -1 : static_cast<int64_t>(pos);
}

bool std_object::contains(string_view target, string_view needle) const
{
    return target.find(needle) != string_view::npos;
}

// Replaces every non-overlapping occurrence of `from` (a plain substring, not a pattern), scanning
// left to right. An empty `from` leaves the string as it is.
blob_result std_object::replace(string_view target, string_view from, string_view to) const
{
    std::string result;
    if (from.empty()) {
        result.assign(target);
    } else {
        result.reserve(target.size());
        size_t pos = 0;
        for (size_t next; (next = target.find(from, pos)) != string_view::npos; pos = next + from.size()) {
            result.append(target.substr(pos, next - pos));
            result.append(to);
        }
        result.append(target.substr(pos));
    }
    smart_blob r{ string_blob_result(result) };
    r.allocate();
    return r.detach();
}

blob_result std_object::regex_object(string_view pattern)
{
    using regex_object_t = invocation::wrapper_object<std::regex>;
    return object_blob_result<regex_object_t>(pattern.data(), pattern.size(), std::regex_constants::ECMAScript);
}

blob_result std_object::regex_search(string_view target, smart_blob re)
{
    optional<std::regex> opreg;
    std::smatch base_match;
    std::regex* pre = nullptr;
    if (re->type == blob_type::string) {
        string_view re_str = as<string_view>(*re);
        opreg.emplace(re_str.data(), re_str.size(), std::regex_constants::ECMAScript);
        pre = &*opreg;
    } else {
        using regex_object_t = invocation::wrapper_object<std::regex>;
        pre = &re.as<regex_object_t>().value;
    }
    
    std::string target_str{ target.begin(), target.end() };
    if (!std::regex_search(target_str, base_match, *pre)) {
        return array_blob_result(span<blob_result>{});
    }
    std::vector<blob_result> pieces;
    pieces.reserve(base_match.size());
    for (std::size_t i = 0; i < base_match.size(); ++i)
    {
        std::ssub_match sub_match = base_match[i];
        std::string piece = sub_match.str();
        pieces.push_back(string_blob_result(piece));
        blob_result_allocate(&pieces.back(), false);
    }
    return array_blob_result(span<blob_result>{ pieces }, true);
}

}
