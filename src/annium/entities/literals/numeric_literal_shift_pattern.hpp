//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "annium/functional/functional.hpp"
#include "annium/entities/literals/numeric_promotion.hpp"

namespace annium {

// Handles `value << count` and `value >> count` of any two integral-kind operands (i8..u64, integer). Unlike the
// operators that join the types of their operands (numeric_literal_bit_and_pattern, ...), the result has the type of
// the value, whatever the type of the count is: see shift_numeric (numeric_promotion.hpp).
class numeric_literal_shift_pattern : public functional::pattern
{
    shift_direction dir_;

public:
    explicit numeric_literal_shift_pattern(shift_direction dir) noexcept : dir_{ dir } {}

    std::expected<functional_match_descriptor_ptr, error_storage>
    try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const& exp) const override;

    std::expected<syntax_expression_result, error_storage>
    apply(fn_compiler_context& ctx, semantic::expression_list_t& el, functional_match_descriptor& md) const override;

    std::ostream& print(environment const&, std::ostream& s) const override
    { return s << (dir_ == shift_direction::left ? "shift_left"sv : "shift_right"sv) << "(value: integral, count: integral)->typeof(value)"sv; }
};

} // namespace annium
