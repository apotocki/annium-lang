//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "runtime_cast_pattern.hpp"

#include "annium/ast/fn_compiler_context.hpp"

#include "annium/entities/prepared_call.hpp"
#include "annium/entities/literals/literal_entity.hpp"

#include "annium/auxiliary.hpp"

namespace annium {

std::expected<functional_match_descriptor_ptr, error_storage> runtime_cast_pattern::try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const& exp) const
{
    // the match, and whether the argument folded to a constant through an implicit cast
    auto match_with = [&ctx, &call](expected_result_t const& arg_exp) -> std::expected<std::pair<functional_match_descriptor_ptr, bool>, error_storage> {
        auto call_session = call.new_session(ctx);
        auto arg_descr = call_session.get_next_positioned_argument(arg_exp);
        if (!arg_descr) return std::unexpected(arg_descr.error());
        if (auto argterm = call_session.unused_argument(); argterm) {
            return std::unexpected(make_error<basic_general_error>(argterm.location(), "argument mismatch"sv, std::move(argterm.value())));
        }
        auto pmd = make_shared<functional_match_descriptor>(call);
        pmd->append_arg(arg_descr->result, arg_descr->expression->location);
        return std::pair{ std::move(pmd), arg_descr->has_been_casted && arg_descr->result.is_const_result };
    };

    auto res = match_with(expected_result_t{ .type = exp.type, .location = call.location, .modifier = value_modifier_t::runtime_value });
    if (!res) return std::unexpected(std::move(res.error()));
    if (exp.type && res->second) {
        // The argument reached the expected type only through an implicit cast that folded to a
        // constant (runtime_cast("ab") as a bool: !empty("ab")). Take the argument as a runtime
        // value of its own type instead and leave the cast to the caller, where it counts as a cast
        // in overload resolution: f(runtime_cast("ab")) with f(runtime string) and f(runtime bool)
        // then picks the string overload instead of being ambiguous.
        if (auto plain = match_with(expected_result_t{ .location = call.location, .modifier = value_modifier_t::runtime_value }); plain) {
            return std::move(plain->first);
        }
    }
    return std::move(res->first);
}

std::expected<syntax_expression_result, error_storage> runtime_cast_pattern::apply(fn_compiler_context& ctx, semantic::expression_list_t& el, functional_match_descriptor& md) const
{
    auto & [_, ser, loc] = md.matches.front();

    // The argument is asked for as a runtime value of the expected type, but an implicit cast to
    // that type can still fold to a constant: `let b: bool = runtime_cast("ab");` resolves "ab" as
    // a bool through implicit_cast(~string) ~> bool, i.e. !empty("ab"), a constant true. Push such
    // a constant as the runtime value runtime_cast promises.
    if (ser.is_const_result) {
        ctx.env().push_back_expression(el, ser.expressions, semantic::push_value{ ser.value() });
        ser.value_or_type = get_entity(ctx.env(), ser.value()).get_type();
        ser.is_const_result = false;
    }
    return std::move(ser);
}

}
