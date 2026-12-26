//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

// The names the compiler itself refers to. An enumerator's name is the annium name, or ENUM_VALUE_STR gives it.
// builtin_ids.gen.hpp (to_string_view and others) is generated from this file by sonia-pygen and committed: see
// IMPLEMENTATION_NOTES.md, "Annotated enums".

#pragma once

#include <cstddef>

#include "sonia/enum_proto.hpp"

namespace annium {

// identifiers: environment::get(builtin_id)
DEFINE_ENUM_PROTO(builtin_id, size_t,
    location,
    call_location ENUM_VALUE_STR("__call_location"),
    call_wants_reference ENUM_VALUE_STR("__call_wants_reference"),
    type ENUM_VALUE_STR("__type"),
    to,
    self,
    size,
    which,
    of,
    from_iterator,
    property,
    method,
    object,
    mask,
    visitor,
    numargs ENUM_VALUE_STR("$$"),
    init,
    result_wants_reference ENUM_VALUE_STR("__result_wants_reference"),
    eof_builtin_id_value ENUM_VALUE_SKIP)

// qualified names of functions and types: environment::get(builtin_qnid)
DEFINE_ENUM_PROTO(builtin_qnid, size_t,
    fn ENUM_VALUE_STR("__fn"),
    idfn ENUM_VALUE_STR("__id"),
    deref ENUM_VALUE_STR("*"),
    ellipsis ENUM_VALUE_STR("..."),
    error,
    assert,
    typename_ ENUM_VALUE_STR("typename"),
    tuple,
    tuple_project,
    array,
    ref,
    rebind,
    deref_call,
    function,
    functor,
    data,
    identifier ENUM_VALUE_STR("__identifier"),
    qname ENUM_VALUE_STR("__qname"),
    object,
    callable,
    string,
    f16,
    f32,
    f64,
    decimal,
    i8,
    u8,
    i16,
    u16,
    i32,
    u32,
    i64,
    u64,
    integer,
    boolean ENUM_VALUE_STR("bool"),
    any,
    union_ ENUM_VALUE_STR("union"),
    size,
    typeof,
    make_tuple,
    make_array,
    iterator,
    has_next,
    next,
    new_ ENUM_VALUE_STR("new"),
    init,
    eq ENUM_VALUE_STR("equal"),
    ne ENUM_VALUE_STR("not_equal"),
    less,
    less_eq,
    greater,
    greater_eq,
    plus ENUM_VALUE_STR("__plus"),
    minus ENUM_VALUE_STR("__minus"),
    multiply ENUM_VALUE_STR("__multiply"),
    divide ENUM_VALUE_STR("__divide"),
    modulo ENUM_VALUE_STR("__modulo"),
    bit_or ENUM_VALUE_STR("__bit_or"),
    bit_and ENUM_VALUE_STR("__bit_and"),
    bit_xor ENUM_VALUE_STR("__bit_xor"),
    shift_left ENUM_VALUE_STR("__shift_left"),
    shift_right ENUM_VALUE_STR("__shift_right"),
    logical_not,
    logical_and ENUM_VALUE_STR("__and"),
    logical_or ENUM_VALUE_STR("__or"),
    implicit_cast,
    runtime_cast,
    reinterpret,
    get,
    set,
    invoke,
    head,
    tail,
    to_string,
    to_integer,
    string_concat ENUM_VALUE_STR("concat"),
    is_const,
    apply,
    empty,
    is_struct,
    tuple_of,
    numeric,
    eof_builtin_qnids_value ENUM_VALUE_SKIP)

}

#ifndef SONIA_DO_NOT_INCLUDE_GEN
#   include "builtin_ids.gen.hpp"
#endif
