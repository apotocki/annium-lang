//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

// Auto-generated file. Do not edit manually.
#pragma once


#include <string_view>
#include <stdexcept>
#include <algorithm>
#include <utility>

namespace annium {

inline std::string_view to_string_view(builtin_id value) noexcept {
    using namespace std::string_view_literals;
    switch (value) {
    case builtin_id::location: return "location"sv;
    case builtin_id::call_location: return "__call_location"sv;
    case builtin_id::call_wants_reference: return "__call_wants_reference"sv;
    case builtin_id::type: return "__type"sv;
    case builtin_id::to: return "to"sv;
    case builtin_id::self: return "self"sv;
    case builtin_id::size: return "size"sv;
    case builtin_id::which: return "which"sv;
    case builtin_id::of: return "of"sv;
    case builtin_id::from_iterator: return "from_iterator"sv;
    case builtin_id::property: return "property"sv;
    case builtin_id::method: return "method"sv;
    case builtin_id::object: return "object"sv;
    case builtin_id::mask: return "mask"sv;
    case builtin_id::visitor: return "visitor"sv;
    case builtin_id::numargs: return "$$"sv;
    case builtin_id::init: return "init"sv;
    case builtin_id::result_wants_reference: return "__result_wants_reference"sv;
    default: return ""sv;
    }
}

inline bool is_valid(builtin_id value) noexcept {
    switch (value) {
    case builtin_id::location:
    case builtin_id::call_location:
    case builtin_id::call_wants_reference:
    case builtin_id::type:
    case builtin_id::to:
    case builtin_id::self:
    case builtin_id::size:
    case builtin_id::which:
    case builtin_id::of:
    case builtin_id::from_iterator:
    case builtin_id::property:
    case builtin_id::method:
    case builtin_id::object:
    case builtin_id::mask:
    case builtin_id::visitor:
    case builtin_id::numargs:
    case builtin_id::init:
    case builtin_id::result_wants_reference:
        return true;
    default:
        return false;
    }
}

inline builtin_id parse_builtin_id(std::string_view str) {
    using namespace std::string_view_literals;
    std::string_view key = str;
    static constexpr std::pair<std::string_view, builtin_id> table[] = {
        { "$$"sv, builtin_id::numargs },
        { "__call_location"sv, builtin_id::call_location },
        { "__call_wants_reference"sv, builtin_id::call_wants_reference },
        { "__result_wants_reference"sv, builtin_id::result_wants_reference },
        { "__type"sv, builtin_id::type },
        { "from_iterator"sv, builtin_id::from_iterator },
        { "init"sv, builtin_id::init },
        { "location"sv, builtin_id::location },
        { "mask"sv, builtin_id::mask },
        { "method"sv, builtin_id::method },
        { "object"sv, builtin_id::object },
        { "of"sv, builtin_id::of },
        { "property"sv, builtin_id::property },
        { "self"sv, builtin_id::self },
        { "size"sv, builtin_id::size },
        { "to"sv, builtin_id::to },
        { "visitor"sv, builtin_id::visitor },
        { "which"sv, builtin_id::which },
    };
    auto it = std::lower_bound(std::begin(table), std::end(table), key,
        [](const auto& p, std::string_view s) { return p.first < s; });
    if (it != std::end(table) && it->first == key)
        return it->second;
    throw std::invalid_argument("Unknown builtin_id value: " + std::string(str));
}

}


#include <string_view>
#include <stdexcept>
#include <algorithm>
#include <utility>

namespace annium {

inline std::string_view to_string_view(builtin_qnid value) noexcept {
    using namespace std::string_view_literals;
    switch (value) {
    case builtin_qnid::fn: return "__fn"sv;
    case builtin_qnid::idfn: return "__id"sv;
    case builtin_qnid::deref: return "*"sv;
    case builtin_qnid::ellipsis: return "..."sv;
    case builtin_qnid::error: return "error"sv;
    case builtin_qnid::assert: return "assert"sv;
    case builtin_qnid::typename_: return "typename"sv;
    case builtin_qnid::tuple: return "tuple"sv;
    case builtin_qnid::tuple_project: return "tuple_project"sv;
    case builtin_qnid::array: return "array"sv;
    case builtin_qnid::ref: return "ref"sv;
    case builtin_qnid::rebind: return "rebind"sv;
    case builtin_qnid::deref_call: return "deref_call"sv;
    case builtin_qnid::function: return "function"sv;
    case builtin_qnid::functor: return "functor"sv;
    case builtin_qnid::data: return "data"sv;
    case builtin_qnid::identifier: return "__identifier"sv;
    case builtin_qnid::qname: return "__qname"sv;
    case builtin_qnid::object: return "object"sv;
    case builtin_qnid::callable: return "callable"sv;
    case builtin_qnid::string: return "string"sv;
    case builtin_qnid::f16: return "f16"sv;
    case builtin_qnid::f32: return "f32"sv;
    case builtin_qnid::f64: return "f64"sv;
    case builtin_qnid::decimal: return "decimal"sv;
    case builtin_qnid::i8: return "i8"sv;
    case builtin_qnid::u8: return "u8"sv;
    case builtin_qnid::i16: return "i16"sv;
    case builtin_qnid::u16: return "u16"sv;
    case builtin_qnid::i32: return "i32"sv;
    case builtin_qnid::u32: return "u32"sv;
    case builtin_qnid::i64: return "i64"sv;
    case builtin_qnid::u64: return "u64"sv;
    case builtin_qnid::integer: return "integer"sv;
    case builtin_qnid::boolean: return "bool"sv;
    case builtin_qnid::any: return "any"sv;
    case builtin_qnid::union_: return "union"sv;
    case builtin_qnid::size: return "size"sv;
    case builtin_qnid::typeof: return "typeof"sv;
    case builtin_qnid::make_tuple: return "make_tuple"sv;
    case builtin_qnid::make_array: return "make_array"sv;
    case builtin_qnid::iterator: return "iterator"sv;
    case builtin_qnid::has_next: return "has_next"sv;
    case builtin_qnid::next: return "next"sv;
    case builtin_qnid::new_: return "new"sv;
    case builtin_qnid::init: return "init"sv;
    case builtin_qnid::eq: return "equal"sv;
    case builtin_qnid::ne: return "not_equal"sv;
    case builtin_qnid::less: return "less"sv;
    case builtin_qnid::less_eq: return "less_eq"sv;
    case builtin_qnid::greater: return "greater"sv;
    case builtin_qnid::greater_eq: return "greater_eq"sv;
    case builtin_qnid::plus: return "__plus"sv;
    case builtin_qnid::minus: return "__minus"sv;
    case builtin_qnid::multiply: return "__multiply"sv;
    case builtin_qnid::divide: return "__divide"sv;
    case builtin_qnid::modulo: return "__modulo"sv;
    case builtin_qnid::bit_or: return "__bit_or"sv;
    case builtin_qnid::bit_and: return "__bit_and"sv;
    case builtin_qnid::bit_xor: return "__bit_xor"sv;
    case builtin_qnid::shift_left: return "__shift_left"sv;
    case builtin_qnid::shift_right: return "__shift_right"sv;
    case builtin_qnid::logical_not: return "logical_not"sv;
    case builtin_qnid::logical_and: return "__and"sv;
    case builtin_qnid::logical_or: return "__or"sv;
    case builtin_qnid::implicit_cast: return "implicit_cast"sv;
    case builtin_qnid::runtime_cast: return "runtime_cast"sv;
    case builtin_qnid::reinterpret: return "reinterpret"sv;
    case builtin_qnid::get: return "get"sv;
    case builtin_qnid::set: return "set"sv;
    case builtin_qnid::invoke: return "invoke"sv;
    case builtin_qnid::head: return "head"sv;
    case builtin_qnid::tail: return "tail"sv;
    case builtin_qnid::to_string: return "to_string"sv;
    case builtin_qnid::to_integer: return "to_integer"sv;
    case builtin_qnid::string_concat: return "concat"sv;
    case builtin_qnid::is_const: return "is_const"sv;
    case builtin_qnid::apply: return "apply"sv;
    case builtin_qnid::empty: return "empty"sv;
    case builtin_qnid::is_struct: return "is_struct"sv;
    case builtin_qnid::tuple_of: return "tuple_of"sv;
    case builtin_qnid::numeric: return "numeric"sv;
    default: return ""sv;
    }
}

inline bool is_valid(builtin_qnid value) noexcept {
    switch (value) {
    case builtin_qnid::fn:
    case builtin_qnid::idfn:
    case builtin_qnid::deref:
    case builtin_qnid::ellipsis:
    case builtin_qnid::error:
    case builtin_qnid::assert:
    case builtin_qnid::typename_:
    case builtin_qnid::tuple:
    case builtin_qnid::tuple_project:
    case builtin_qnid::array:
    case builtin_qnid::ref:
    case builtin_qnid::rebind:
    case builtin_qnid::deref_call:
    case builtin_qnid::function:
    case builtin_qnid::functor:
    case builtin_qnid::data:
    case builtin_qnid::identifier:
    case builtin_qnid::qname:
    case builtin_qnid::object:
    case builtin_qnid::callable:
    case builtin_qnid::string:
    case builtin_qnid::f16:
    case builtin_qnid::f32:
    case builtin_qnid::f64:
    case builtin_qnid::decimal:
    case builtin_qnid::i8:
    case builtin_qnid::u8:
    case builtin_qnid::i16:
    case builtin_qnid::u16:
    case builtin_qnid::i32:
    case builtin_qnid::u32:
    case builtin_qnid::i64:
    case builtin_qnid::u64:
    case builtin_qnid::integer:
    case builtin_qnid::boolean:
    case builtin_qnid::any:
    case builtin_qnid::union_:
    case builtin_qnid::size:
    case builtin_qnid::typeof:
    case builtin_qnid::make_tuple:
    case builtin_qnid::make_array:
    case builtin_qnid::iterator:
    case builtin_qnid::has_next:
    case builtin_qnid::next:
    case builtin_qnid::new_:
    case builtin_qnid::init:
    case builtin_qnid::eq:
    case builtin_qnid::ne:
    case builtin_qnid::less:
    case builtin_qnid::less_eq:
    case builtin_qnid::greater:
    case builtin_qnid::greater_eq:
    case builtin_qnid::plus:
    case builtin_qnid::minus:
    case builtin_qnid::multiply:
    case builtin_qnid::divide:
    case builtin_qnid::modulo:
    case builtin_qnid::bit_or:
    case builtin_qnid::bit_and:
    case builtin_qnid::bit_xor:
    case builtin_qnid::shift_left:
    case builtin_qnid::shift_right:
    case builtin_qnid::logical_not:
    case builtin_qnid::logical_and:
    case builtin_qnid::logical_or:
    case builtin_qnid::implicit_cast:
    case builtin_qnid::runtime_cast:
    case builtin_qnid::reinterpret:
    case builtin_qnid::get:
    case builtin_qnid::set:
    case builtin_qnid::invoke:
    case builtin_qnid::head:
    case builtin_qnid::tail:
    case builtin_qnid::to_string:
    case builtin_qnid::to_integer:
    case builtin_qnid::string_concat:
    case builtin_qnid::is_const:
    case builtin_qnid::apply:
    case builtin_qnid::empty:
    case builtin_qnid::is_struct:
    case builtin_qnid::tuple_of:
    case builtin_qnid::numeric:
        return true;
    default:
        return false;
    }
}

inline builtin_qnid parse_builtin_qnid(std::string_view str) {
    using namespace std::string_view_literals;
    std::string_view key = str;
    static constexpr std::pair<std::string_view, builtin_qnid> table[] = {
        { "*"sv, builtin_qnid::deref },
        { "..."sv, builtin_qnid::ellipsis },
        { "__and"sv, builtin_qnid::logical_and },
        { "__bit_and"sv, builtin_qnid::bit_and },
        { "__bit_or"sv, builtin_qnid::bit_or },
        { "__bit_xor"sv, builtin_qnid::bit_xor },
        { "__divide"sv, builtin_qnid::divide },
        { "__fn"sv, builtin_qnid::fn },
        { "__id"sv, builtin_qnid::idfn },
        { "__identifier"sv, builtin_qnid::identifier },
        { "__minus"sv, builtin_qnid::minus },
        { "__modulo"sv, builtin_qnid::modulo },
        { "__multiply"sv, builtin_qnid::multiply },
        { "__or"sv, builtin_qnid::logical_or },
        { "__plus"sv, builtin_qnid::plus },
        { "__qname"sv, builtin_qnid::qname },
        { "__shift_left"sv, builtin_qnid::shift_left },
        { "__shift_right"sv, builtin_qnid::shift_right },
        { "any"sv, builtin_qnid::any },
        { "apply"sv, builtin_qnid::apply },
        { "array"sv, builtin_qnid::array },
        { "assert"sv, builtin_qnid::assert },
        { "bool"sv, builtin_qnid::boolean },
        { "callable"sv, builtin_qnid::callable },
        { "concat"sv, builtin_qnid::string_concat },
        { "data"sv, builtin_qnid::data },
        { "decimal"sv, builtin_qnid::decimal },
        { "deref_call"sv, builtin_qnid::deref_call },
        { "empty"sv, builtin_qnid::empty },
        { "equal"sv, builtin_qnid::eq },
        { "error"sv, builtin_qnid::error },
        { "f16"sv, builtin_qnid::f16 },
        { "f32"sv, builtin_qnid::f32 },
        { "f64"sv, builtin_qnid::f64 },
        { "function"sv, builtin_qnid::function },
        { "functor"sv, builtin_qnid::functor },
        { "get"sv, builtin_qnid::get },
        { "greater"sv, builtin_qnid::greater },
        { "greater_eq"sv, builtin_qnid::greater_eq },
        { "has_next"sv, builtin_qnid::has_next },
        { "head"sv, builtin_qnid::head },
        { "i16"sv, builtin_qnid::i16 },
        { "i32"sv, builtin_qnid::i32 },
        { "i64"sv, builtin_qnid::i64 },
        { "i8"sv, builtin_qnid::i8 },
        { "implicit_cast"sv, builtin_qnid::implicit_cast },
        { "init"sv, builtin_qnid::init },
        { "integer"sv, builtin_qnid::integer },
        { "invoke"sv, builtin_qnid::invoke },
        { "is_const"sv, builtin_qnid::is_const },
        { "is_struct"sv, builtin_qnid::is_struct },
        { "iterator"sv, builtin_qnid::iterator },
        { "less"sv, builtin_qnid::less },
        { "less_eq"sv, builtin_qnid::less_eq },
        { "logical_not"sv, builtin_qnid::logical_not },
        { "make_array"sv, builtin_qnid::make_array },
        { "make_tuple"sv, builtin_qnid::make_tuple },
        { "new"sv, builtin_qnid::new_ },
        { "next"sv, builtin_qnid::next },
        { "not_equal"sv, builtin_qnid::ne },
        { "numeric"sv, builtin_qnid::numeric },
        { "object"sv, builtin_qnid::object },
        { "rebind"sv, builtin_qnid::rebind },
        { "ref"sv, builtin_qnid::ref },
        { "reinterpret"sv, builtin_qnid::reinterpret },
        { "runtime_cast"sv, builtin_qnid::runtime_cast },
        { "set"sv, builtin_qnid::set },
        { "size"sv, builtin_qnid::size },
        { "string"sv, builtin_qnid::string },
        { "tail"sv, builtin_qnid::tail },
        { "to_integer"sv, builtin_qnid::to_integer },
        { "to_string"sv, builtin_qnid::to_string },
        { "tuple"sv, builtin_qnid::tuple },
        { "tuple_of"sv, builtin_qnid::tuple_of },
        { "tuple_project"sv, builtin_qnid::tuple_project },
        { "typename"sv, builtin_qnid::typename_ },
        { "typeof"sv, builtin_qnid::typeof },
        { "u16"sv, builtin_qnid::u16 },
        { "u32"sv, builtin_qnid::u32 },
        { "u64"sv, builtin_qnid::u64 },
        { "u8"sv, builtin_qnid::u8 },
        { "union"sv, builtin_qnid::union_ },
    };
    auto it = std::lower_bound(std::begin(table), std::end(table), key,
        [](const auto& p, std::string_view s) { return p.first < s; });
    if (it != std::end(table) && it->first == key)
        return it->second;
    throw std::invalid_argument("Unknown builtin_qnid value: " + std::string(str));
}

}
