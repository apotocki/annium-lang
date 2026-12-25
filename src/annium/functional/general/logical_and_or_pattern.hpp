//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "annium/functional/functional.hpp"

namespace annium {

// `a && b` (`__and`) and `a || b` (`__or`). The right operand is lazy: its code is placed into the
// branch that needs it, so it runs only if the left one is true (`&&`) or false (`||`). The left
// operand is evaluated exactly once and must be convertible to bool, as the condition of an `if`.
//
//   a && b  -- b if a is true, else false
//   a || b  -- a if a is true, else b
//
// Result type: the set of values either path can yield (for `||` without the members of a union-typed
// `a` that are known to be false), see make_result_field() in the .cpp: one type if the set comes down
// to one type (`bool && bool` is a bool), otherwise a union.
//
// A constant left operand selects the result at compile time; an operand that is not selected isn't
// analyzed at all, like the dead branch of an `if` with a constant condition.
//
// Both have the lowest weight: any overload of `__and`/`__or` declared in a script wins.
class logical_and_pattern : public functional::pattern
{
public:
    inline logical_and_pattern() noexcept : functional::pattern{ functional::default_pattern_implementation_weight } {}

    std::expected<functional_match_descriptor_ptr, error_storage>
    try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const&) const override;

    std::expected<syntax_expression_result, error_storage>
    apply(fn_compiler_context&, semantic::expression_list_t&, functional_match_descriptor&) const override;

    std::ostream& print(environment const&, std::ostream& s) const override { return s << "__and(~bool, lazy _)"sv; }
};

class logical_or_pattern : public functional::pattern
{
public:
    inline logical_or_pattern() noexcept : functional::pattern{ functional::default_pattern_implementation_weight } {}

    std::expected<functional_match_descriptor_ptr, error_storage>
    try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const&) const override;

    std::expected<syntax_expression_result, error_storage>
    apply(fn_compiler_context&, semantic::expression_list_t&, functional_match_descriptor&) const override;

    std::ostream& print(environment const&, std::ostream& s) const override { return s << "__or(~bool, lazy _)"sv; }
};

} // namespace annium
