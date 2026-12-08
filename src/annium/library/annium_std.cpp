//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "std.hpp"

#include <regex>
#include <cstdio>

#include <numetron/basic_integer.hpp>

#include <dataforge/unicode/utf.hpp>
#include <dataforge/quark_push_iterator.hpp>
#ifdef ANNIUM_WITH_ICU
#   include <dataforge/unicode/icu.hpp>
#endif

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
    mr.register_method<&std_object::encode>("encode"sv);
    mr.register_method<&std_object::decode>("decode"sv);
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

//// encode/decode: a string (UTF-8) <-> its bytes in a named encoding, through dataforge's converters.
// UTF-8, UTF-16LE/BE and UTF-32LE/BE are converted by dataforge itself; any other name goes to ICU when
// built with ANNIUM_WITH_ICU (AnniumWithIcu in Directory.Build.targets, ANNIUM_WITH_ICU in CMake) and is
// an error otherwise. `replace`: an ill-formed sequence of the input becomes U+FFFD (a character the
// target encoding can't represent becomes '?'), otherwise the call fails.
namespace {

enum class utf_encoding { none, utf8, utf16le, utf16be, utf32le, utf32be };

// "UTF-8", "utf8", "UTF_16LE", ... -> the encoding dataforge converts without ICU
utf_encoding utf_encoding_of(string_view name)
{
    std::string n;
    for (char c : name) {
        if (c == '-' || c == '_' || c == ' ') continue;
        n.push_back((c >= 'A' && c <= 'Z') ? static_cast<char>(c - 'A' + 'a') : c);
    }
    if (n == "utf8") return utf_encoding::utf8;
    if (n == "utf16le") return utf_encoding::utf16le;
    if (n == "utf16be") return utf_encoding::utf16be;
    if (n == "utf32le") return utf_encoding::utf32le;
    if (n == "utf32be") return utf_encoding::utf32be;
    return utf_encoding::none;
}

// Pushes `input` through the quark chain into `out`.
template <typename ChainT, typename InputT, typename OutT>
void convert_into(ChainT&& chain, std::span<const InputT> input, OutT& out)
{
    dataforge::quark_push_iterator it{ std::forward<ChainT>(chain), std::back_inserter(out) };
    using input_element_type = typename decltype(it)::converter_type::input_element_type;
    if (!input.empty()) {
        it << dataforge::span_cast<const input_element_type>(input);
    }
    it.finish();
}

#ifdef ANNIUM_WITH_ICU
// The error handler of dataforge's ICU quarks (see icu_basic_escaper_handler): with `replace`, a character
// the encoding can't represent becomes '?' and an ill-formed byte sequence U+FFFD; otherwise the first such
// place is kept in `failure` (the converter goes on: ICU's callbacks can't throw) and the caller fails.
struct icu_error_handler
{
    bool replace = false;
    std::string* failure = nullptr;
    mutable std::vector<char16_t> replacement;

    std::span<const char16_t> char16_replacement() const { return replacement; }
    void replacement_clear() { replacement.clear(); }

    static bool is_conversion_error(UErrorCode const* e)
    {
        return *e == U_INVALID_CHAR_FOUND || *e == U_TRUNCATED_CHAR_FOUND || *e == U_ILLEGAL_CHAR_FOUND;
    }

    void fail(std::string msg) const
    {
        if (failure && failure->empty()) *failure = std::move(msg);
    }

    // from Unicode: `cp` can't be encoded
    void operator()(UChar32 cp, UErrorCode* e) const
    {
        if (!is_conversion_error(e)) return;
        if (!replacement.empty()) { // the replacement itself can't be encoded
            replacement.clear();
            return;
        }
        if (replace) {
            replacement.push_back(u'?');
        } else {
            char buf[64];
            std::snprintf(buf, sizeof buf, "U+%04X can't be encoded", static_cast<unsigned>(cp));
            fail(buf);
        }
    }

    // to Unicode: `units` are ill-formed
    void operator()(std::span<const char> units, UErrorCode* e) const
    {
        if (!is_conversion_error(e)) return;
        if (replace) {
            replacement.push_back(0xFFFD);
        } else {
            std::string msg = "ill-formed input:";
            for (char c : units) {
                char buf[8];
                std::snprintf(buf, sizeof buf, " %02X", static_cast<unsigned>(static_cast<unsigned char>(c)));
                msg += buf;
            }
            fail(std::move(msg));
        }
    }

    [[noreturn]] void operator()(std::string const& err) const
    {
        throw std::runtime_error((failure && !failure->empty()) ? *failure : err);
    }

    [[noreturn]] void operator()(std::string const& err, std::string const&, UErrorCode errCode) const
    {
        throw std::runtime_error(errCode == U_FILE_ACCESS_ERROR ? std::string{ "unknown encoding" } : err + ", ICU error " + std::to_string((int)errCode));
    }

    [[noreturn]] void operator()(std::string const& err, UErrorCode errCode, UConverter*) const
    {
        throw std::runtime_error(err + ", ICU error " + std::to_string((int)errCode));
    }
};
#endif

template <typename Utf8QrkT>
blob_result encode_impl(string_view text, string_view encoding, bool replace, Utf8QrkT const& utf8src)
{
    using namespace dataforge;
    std::vector<uint8_t> out;
    auto input = std::span{ reinterpret_cast<char8_t const*>(text.data()), text.size() };
    switch (utf_encoding_of(encoding)) {
    case utf_encoding::utf8: convert_into(utf8src | utf32 | utf8, input, out); break;
    case utf_encoding::utf16le: convert_into(utf8src | utf16 | le, input, out); break;
    case utf_encoding::utf16be: convert_into(utf8src | utf16 | be, input, out); break;
    case utf_encoding::utf32le: convert_into(utf8src | utf32 | le, input, out); break;
    case utf_encoding::utf32be: convert_into(utf8src | utf32 | be, input, out); break;
    default: {
#ifdef ANNIUM_WITH_ICU
        std::string name{ encoding }, failure;
        icu_qrk<icu_error_handler> target{ name.c_str() };
        target.errh_.replace = replace;
        target.errh_.failure = &failure;
        convert_into(utf8src | utf16 | target, input, out);
        if (!failure.empty()) throw std::runtime_error(failure);
#else
        (void)replace;
        throw std::runtime_error("unknown encoding (built without ICU: UTF-8, UTF-16LE/BE, UTF-32LE/BE only)");
#endif
    }
    }
    return array_blob_result(std::span<uint8_t>{ out }, true);
}

template <typename Utf16QrkT, typename Utf32QrkT>
blob_result decode_impl(std::span<const uint8_t> bytes, string_view encoding, bool replace, Utf16QrkT const& utf16src, Utf32QrkT const& utf32src)
{
    using namespace dataforge;
    std::string out;
    utf_encoding enc = utf_encoding_of(encoding);
    // a tail too short for one UTF-16/32 code unit
    size_t unit = (enc == utf_encoding::utf16le || enc == utf_encoding::utf16be) ? 2 : (enc == utf_encoding::utf32le || enc == utf_encoding::utf32be) ? 4 : 1;
    size_t tail = bytes.size() % unit;
    if (tail && !replace) throw std::runtime_error("unfinished code unit at the end");
    auto input = bytes.first(bytes.size() - tail);
    switch (enc) {
    case utf_encoding::utf8: {
        auto chars = std::span{ reinterpret_cast<char8_t const*>(input.data()), input.size() };
        if (replace) {
            utf8_qrk<replace_error_handler> utf8r;
            convert_into(utf8r | utf32 | utf8, chars, out);
        } else {
            convert_into(utf8 | utf32 | utf8, chars, out);
        }
        break;
    }
    case utf_encoding::utf16le: convert_into(le | utf16src | utf8, input, out); break;
    case utf_encoding::utf16be: convert_into(be | utf16src | utf8, input, out); break;
    case utf_encoding::utf32le: convert_into(le | utf32src | utf8, input, out); break;
    case utf_encoding::utf32be: convert_into(be | utf32src | utf8, input, out); break;
    default: {
#ifdef ANNIUM_WITH_ICU
        std::string name{ encoding }, failure;
        icu_qrk<icu_error_handler> source{ name.c_str() };
        source.errh_.replace = replace;
        source.errh_.failure = &failure;
        convert_into(source | utf16 | utf8, std::span{ reinterpret_cast<char const*>(input.data()), input.size() }, out);
        if (!failure.empty()) throw std::runtime_error(failure);
#else
        throw std::runtime_error("unknown encoding (built without ICU: UTF-8, UTF-16LE/BE, UTF-32LE/BE only)");
#endif
    }
    }
    if (tail) out += "\xEF\xBF\xBD"; // U+FFFD for the incomplete code unit
    smart_blob r{ string_blob_result(out) };
    r.allocate();
    return r.detach();
}

}

blob_result std_object::encode(string_view text, string_view encoding, bool replace) const
{
    using namespace dataforge;
    try {
        if (replace) {
            utf8_qrk<replace_error_handler> utf8r;
            return encode_impl(text, encoding, true, utf8r);
        }
        return encode_impl(text, encoding, false, utf8);
    } catch (std::exception const& e) {
        throw exception("encode to '" + std::string{ encoding } + "': " + e.what());
    }
}

blob_result std_object::decode(std::span<const uint8_t> bytes, string_view encoding, bool replace) const
{
    using namespace dataforge;
    try {
        if (replace) {
            utf16_qrk<replace_error_handler> utf16r;
            utf32_qrk<replace_error_handler> utf32r;
            return decode_impl(bytes, encoding, true, utf16r, utf32r);
        }
        return decode_impl(bytes, encoding, false, utf16, utf32);
    } catch (std::exception const& e) {
        throw exception("decode from '" + std::string{ encoding } + "': " + e.what());
    }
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
