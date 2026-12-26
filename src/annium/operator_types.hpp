//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

// The operators of the syntax tree. operator_types.gen.hpp (to_string_view and others) is generated from this file by
// sonia-pygen and committed: see IMPLEMENTATION_NOTES.md, "Annotated enums".

#pragma once

#include "sonia/enum_proto.hpp"

namespace annium {

DEFINE_ENUM_PROTO(unary_operator_type, int,
    NEGATE,
    DEREF,
    ELLIPSIS,
    MINUS)

DEFINE_ENUM_PROTO(binary_operator_type, int,
    ASSIGN,
    LOGIC_AND,
    LOGIC_OR,
    BIT_OR,
    BIT_XOR,
    BIT_AND,
    SHIFT_LEFT,
    SHIFT_RIGHT,
    CONCAT,
    PLUS,
    MINUS,
    MUL,
    DIV,
    MOD,
    EQ,
    NE,
    LESS,
    LESS_EQ,
    GREATER,
    GREATER_EQ,
    CAST)

}

#ifndef SONIA_DO_NOT_INCLUDE_GEN
#   include "operator_types.gen.hpp"
#endif
