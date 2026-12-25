//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "numeric_literal_shift_pattern.hpp"

#include "annium/entities/prepared_call.hpp"

#include "annium/ast/fn_compiler_context.hpp"
#include "annium/errors/type_mismatch_error.hpp"

#include "annium/entities/literals/literal_entity.hpp"

#include "annium/auxiliary.hpp"
#include "sonia/utility/invocation/invocation.hpp"

namespace annium {

namespace {

struct shift_operand
{
    generic_literal_entity const* literal = nullptr; // nullptr for a runtime operand
    builtin_eid type;
};

std::expected<shift_operand, error_storage>
get_shift_operand(environment& e, syntax_expression_result const& er, resource_location const& loc)
{
    shift_operand result;
    entity_identifier type_id;
    if (er.is_const_result) {
        entity const& ent = get_entity(e, er.value());
        type_id = ent.get_type();
        result.literal = dynamic_cast<generic_literal_entity const*>(&ent);
    } else {
        type_id = er.type();
    }
    result.type = static_cast<builtin_eid>(type_id.value);
    if (!is_integral_kind_eid(result.type)) {
        return std::unexpected(make_error<type_mismatch_error>(loc, type_id, "an integer type"sv));
    }
    return result;
}

} // anonymous namespace

std::expected<functional_match_descriptor_ptr, error_storage>
numeric_literal_shift_pattern::try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const&) const
{
    environment& e = ctx.env();
    auto call_session = call.new_session(ctx);

    auto value_descr = call_session.get_next_positioned_argument();
    if (!value_descr) return std::unexpected(std::move(value_descr.error()));
    auto value = get_shift_operand(e, value_descr->result, value_descr->expression->location);
    if (!value) return std::unexpected(std::move(value.error()));

    auto count_descr = call_session.get_next_positioned_argument();
    if (!count_descr) return std::unexpected(std::move(count_descr.error()));
    resource_location const count_loc = count_descr->expression->location;
    auto count = get_shift_operand(e, count_descr->result, count_loc);
    if (!count) return std::unexpected(std::move(count.error()));

    if (auto argterm = call_session.unused_argument(); argterm) {
        return std::unexpected(make_error<basic_general_error>(argterm.location(), "argument mismatch"sv, std::move(argterm.value())));
    }

    auto pmd = make_shared<functional_match_descriptor>(call);
    pmd->append_arg(value_descr->result, value_descr->expression->location);
    pmd->append_arg(count_descr->result, count_loc);

    if (count->literal) {
        numetron::integer_view n = count->literal->value().as<numetron::integer_view>();
        if (string_view err = shift_count_error(n, value->type, dir_); !err.empty()) {
            return std::unexpected(make_error<basic_general_error>(count_loc, err, count_descr->result.value()));
        }
        if (value->literal) {
            smart_blob folded = shift_numeric(value->literal->value(), n, value->type, dir_);
            pmd->signature.result.emplace(e.make_generic_entity(std::move(folded), e.get(value->type)).id, true);
            return pmd;
        }
    }
    pmd->signature.result.emplace(e.get(value->type), false);
    return pmd;
}

std::expected<syntax_expression_result, error_storage>
numeric_literal_shift_pattern::apply(fn_compiler_context& ctx, semantic::expression_list_t& el, functional_match_descriptor& md) const
{
    environment& e = ctx.env();
    field_descriptor const& result_field = *md.signature.result;
    syntax_expression_result result{
        .value_or_type = result_field.entity_id(),
        .is_const_result = result_field.is_const()
    };
    if (result.is_const_result) return result; // folded by try_match

    for (auto& [_, er, loc] : md.matches) {
        if (er.is_const_result) {
            generic_literal_entity const& literal = static_cast<generic_literal_entity const&>(get_entity(e, er.value()));
            builtin_eid type = static_cast<builtin_eid>(literal.get_type().value);
            e.push_back_expression(el, result.expressions,
                semantic::push_value{ integer_view_to_numeric(literal.value().as<numetron::integer_view>(), type) });
        } else {
            append_semantic_result(el, er, result);
        }
    }
    // the static type: the blob of a value can be of another one (an `integer` made by a native function, for example)
    e.push_back_expression(el, result.expressions,
        semantic::push_value{ smart_blob{ ui32_blob_result(static_cast<uint32_t>(result_field.entity_id().value)) } });
    e.push_back_expression(el, result.expressions, semantic::invoke_function(
        e.get(dir_ == shift_direction::left ? builtin_eid::shift_left_numeric : builtin_eid::shift_right_numeric)));
    return result;
}

} // namespace annium
