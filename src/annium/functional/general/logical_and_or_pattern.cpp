//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "logical_and_or_pattern.hpp"

#include <algorithm>

#include "annium/ast/fn_compiler_context.hpp"

#include "annium/entities/prepared_call.hpp"
#include "annium/entities/signatured_entity.hpp"
#include "annium/errors/cast_error.hpp"
#include "annium/auxiliary.hpp"

#include "sonia/utility/invocation/invocation.hpp"

namespace annium {

namespace {

// A possible value of an operand: a constant (is_const() is true) or any value of a type.
using fields_type = small_vector<field_descriptor, 4>;

enum class truth_kind : uint8_t { always, never, runtime };

struct truth_descriptor
{
    truth_kind kind;
    // `runtime` only: turns the value on the top of the stack into a bool; for a constant, pushes a bool.
    // Empty for a bool, which is its own truth.
    syntax_expression_result expression;
};

class logical_match_descriptor : public functional_match_descriptor
{
public:
    using functional_match_descriptor::functional_match_descriptor;

    syntax_expression_result lhs;
    resource_location lhs_loc;
    optional<syntax_expression_result> rhs; // empty if a constant left operand makes it unreachable
    resource_location rhs_loc;

    // `||` only
    fields_type lhs_fields;                     // one element if the left operand isn't a union
    small_vector<truth_descriptor, 4> truths;   // of lhs_fields
    bool lhs_is_union = false;
    bool lhs_is_enum_union = false;             // the runtime value of the union is the bare `which`
};

field_descriptor to_field(syntax_expression_result const& er)
{
    return field_descriptor{ er.value_or_type, er.is_const_result };
}

entity_signature const* get_union_signature(environment const& env, entity_identifier type)
{
    entity_signature const* sig = get_entity(env, type).signature();
    return sig && sig->name == env.get(builtin_qnid::union_) ? sig : nullptr;
}

bool contains(auto const& fields, field_descriptor const& f)
{
    return std::ranges::any_of(fields, [&f](field_descriptor const& fd) {
        return fd.entity_id() == f.entity_id() && fd.is_const() == f.is_const();
    });
}

// The narrowest single description of all `candidates`: a constant if they are all the same one; a type
// if one covers the others (a type covers its constants, `true` and `false` make a bool, a union covers
// its members); otherwise a new union.
field_descriptor make_result_field(environment& env, fields_type const& candidates)
{
    small_vector<entity_identifier, 4> values, types;
    auto add = [](auto& set, entity_identifier eid) {
        if (std::ranges::find(set, eid) == set.end()) set.push_back(eid);
    };
    for (field_descriptor const& fd : candidates) {
        if (fd.is_const()) add(values, fd.entity_id());
        else add(types, fd.entity_id());
    }

    auto has_value = [&values](entity_identifier eid) { return std::ranges::find(values, eid) != values.end(); };
    if (has_value(env.get(builtin_eid::true_)) && has_value(env.get(builtin_eid::false_))) {
        add(types, env.get(builtin_eid::boolean));
    }

    fields_type fields;
    for (entity_identifier const& eid : values) {
        if (std::ranges::find(types, get_entity(env, eid).get_type()) == types.end()) {
            fields.push_back(field_descriptor{ eid, true });
        }
    }
    for (entity_identifier const& eid : types) {
        fields.push_back(field_descriptor{ eid, false });
    }

    BOOST_ASSERT(!fields.empty());
    if (fields.size() == 1) return fields.front();

    for (entity_identifier const& eid : types) {
        if (entity_signature const* usig = get_union_signature(env, eid); usig) {
            bool covers = std::ranges::all_of(fields, [&](field_descriptor const& fd) {
                return (!fd.is_const() && fd.entity_id() == eid) || contains(usig->fields(), fd);
            });
            if (covers) return field_descriptor{ eid, false };
        }
    }

    entity_signature usig(env.get(builtin_qnid::union_), env.get(builtin_eid::typename_));
    for (field_descriptor const& fd : fields) usig.push_back(fd);
    return field_descriptor{ env.make_basic_signatured_entity(std::move(usig)).id, false };
}

// Casts `er` to a runtime value of `type`; a runtime `er` is cast in place, on the top of the stack.
std::expected<syntax_expression_result, error_storage>
cast_result(fn_compiler_context& ctx, semantic::expression_list_t& el, syntax_expression_result er, resource_location const& loc, entity_identifier type)
{
    if (!er.is_const_result && er.type() == type) return er;

    call_builder cast_call{ loc };
    if (er.is_const_result) {
        cast_call.emplace_back(loc, entity_identifier{ er.value() });
    } else {
        cast_call.emplace_back(loc, top_stack_value_expression{ .type = er.type() });
    }
    auto res = ctx.find_and_apply(builtin_qnid::implicit_cast, cast_call, el,
        expected_result_t{ .type = type, .location = loc, .modifier = value_modifier_t::runtime_value });
    if (!res) {
        return std::unexpected(append_cause(
            make_error<cast_error>(loc, get_result_type(ctx.env(), er), type),
            std::move(res.error())));
    }
    BOOST_ASSERT(!res->is_const_result);

    // the operand's own code goes first
    syntax_expression_result result{ .value_or_type = type, .is_const_result = false };
    append_semantic_result(el, er, result);
    append_semantic_result(el, *res, result);
    return result;
}

// Is a value described by `field` true?
std::expected<truth_descriptor, error_storage>
get_truth(fn_compiler_context& ctx, semantic::expression_list_t& el, field_descriptor const& field, resource_location const& loc)
{
    environment& env = ctx.env();
    entity_identifier const bool_type = env.get(builtin_eid::boolean);

    auto of_constant = [&env](entity_identifier v) {
        return truth_descriptor{ v == env.get(builtin_eid::true_) ? truth_kind::always : truth_kind::never, {} };
    };

    entity_identifier type;
    call_builder cast_call{ loc };
    if (field.is_const()) {
        type = get_entity(env, field.entity_id()).get_type();
        if (type == bool_type) return of_constant(field.entity_id());
        cast_call.emplace_back(loc, entity_identifier{ field.entity_id() });
    } else {
        type = field.entity_id();
        if (type == bool_type) {
            return truth_descriptor{ truth_kind::runtime, { .value_or_type = bool_type, .is_const_result = false } };
        }
        cast_call.emplace_back(loc, top_stack_value_expression{ .type = type });
    }

    auto res = ctx.find_and_apply(builtin_qnid::implicit_cast, cast_call, el, expected_result_t{ .type = bool_type, .location = loc });
    if (!res) {
        return std::unexpected(append_cause(make_error<cast_error>(loc, type, bool_type), std::move(res.error())));
    }
    if (res->is_const_result) return of_constant(res->value());
    return truth_descriptor{ truth_kind::runtime, std::move(*res) };
}

error_storage check_arguments(prepared_call const& call)
{
    if (call.args.size() == 2) return {};
    return make_error<basic_general_error>(call.location, "two arguments are expected"sv);
}

error_storage resolve_rhs(prepared_call::session& call_session, logical_match_descriptor& md)
{
    auto rhs_descr = call_session.get_next_positioned_argument();
    if (!rhs_descr) return std::move(rhs_descr.error());
    md.rhs = std::move(rhs_descr->result);
    md.rhs_loc = rhs_descr->expression->location;
    md.append_arg(*md.rhs, md.rhs_loc);
    return {};
}

void push_bool(environment& env, semantic::expression_list_t& el, semantic::expression_span& sp, bool v)
{
    env.push_back_expression(el, sp, semantic::push_value{ smart_blob{ bool_blob_result(v) } });
}

// Appends `er`, as the value of the whole operator described by `result_field`, to a branch.
error_storage append_value_to_branch(fn_compiler_context& ctx, semantic::expression_list_t& el, syntax_expression_result er,
    resource_location const& loc, field_descriptor const& result_field, syntax_expression_result& branch)
{
    if (!result_field.is_const()) {
        auto res = cast_result(ctx, el, std::move(er), loc, result_field.entity_id());
        if (!res) return std::move(res.error());
        append_semantic_result(el, *res, branch);
    } else {
        // the value itself has no runtime representation, but its evaluation can have side effects
        BOOST_ASSERT(er.is_const_result && er.value() == result_field.entity_id());
        append_semantic_result(el, er, branch);
    }
    return {};
}

// Appends a conditional that consumes the bool on the top of the stack.
void append_conditional(environment& env, semantic::expression_list_t& el, syntax_expression_result& true_branch,
    syntax_expression_result& false_branch, syntax_expression_result& result)
{
    env.push_back_expression(el, result.expressions, semantic::conditional_t{});
    semantic::conditional_t& cond = get<semantic::conditional_t>(result.expressions.back());
    append_semantic_result_to_lazy_branch(env, el, true_branch, result, cond.true_branch);
    append_semantic_result_to_lazy_branch(env, el, false_branch, result, cond.false_branch);
}

} // anonymous namespace

std::expected<functional_match_descriptor_ptr, error_storage>
logical_and_pattern::try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const&) const
{
    environment& env = ctx.env();
    if (auto err = check_arguments(call); err) return std::unexpected(std::move(err));

    auto call_session = call.new_session(ctx);
    auto pmd = make_shared<logical_match_descriptor>(call);

    auto lhs_descr = call_session.get_next_positioned_argument(expected_result_t{ .type = env.get(builtin_eid::boolean), .location = call.location });
    if (!lhs_descr) return std::unexpected(std::move(lhs_descr.error()));
    pmd->lhs = std::move(lhs_descr->result);
    pmd->lhs_loc = lhs_descr->expression->location;
    pmd->append_arg(pmd->lhs, pmd->lhs_loc);

    fields_type candidates;
    if (!pmd->lhs.is_const_result || pmd->lhs.value() == env.get(builtin_eid::false_)) {
        candidates.push_back(field_descriptor{ env.get(builtin_eid::false_), true });
    }
    if (!pmd->lhs.is_const_result || pmd->lhs.value() == env.get(builtin_eid::true_)) {
        if (auto err = resolve_rhs(call_session, *pmd); err) return std::unexpected(std::move(err));
        candidates.push_back(to_field(*pmd->rhs));
    }
    pmd->signature.result = make_result_field(env, candidates);
    return pmd;
}

std::expected<syntax_expression_result, error_storage>
logical_and_pattern::apply(fn_compiler_context& ctx, semantic::expression_list_t& el, functional_match_descriptor& amd) const
{
    environment& env = ctx.env();
    auto& md = static_cast<logical_match_descriptor&>(amd);
    field_descriptor const result_field = *md.signature.result;

    syntax_expression_result result{ .value_or_type = result_field.entity_id(), .is_const_result = result_field.is_const() };
    append_semantic_result(el, md.lhs, result);

    if (md.lhs.is_const_result) {
        if (md.rhs) append_semantic_result(el, *md.rhs, result);
        return result;
    }

    if (md.rhs->is_const_result && md.rhs->value() == env.get(builtin_eid::true_) && !md.rhs->expressions) {
        return result; // `a && true` is the truth of `a`, which is already on the stack
    }

    syntax_expression_result true_branch{ .is_const_result = false }, false_branch{ .is_const_result = false };
    if (auto err = append_value_to_branch(ctx, el, std::move(*md.rhs), md.rhs_loc, result_field, true_branch); err) {
        return std::unexpected(std::move(err));
    }
    syntax_expression_result false_er{ .value_or_type = env.get(builtin_eid::false_), .is_const_result = true };
    if (auto err = append_value_to_branch(ctx, el, std::move(false_er), md.call_location, result_field, false_branch); err) {
        return std::unexpected(std::move(err));
    }
    append_conditional(env, el, true_branch, false_branch, result);
    return result;
}

std::expected<functional_match_descriptor_ptr, error_storage>
logical_or_pattern::try_match(fn_compiler_context& ctx, prepared_call const& call, expected_result_t const&) const
{
    environment& env = ctx.env();
    if (auto err = check_arguments(call); err) return std::unexpected(std::move(err));

    auto call_session = call.new_session(ctx);
    auto pmd = make_shared<logical_match_descriptor>(call);

    auto lhs_descr = call_session.get_next_positioned_argument();
    if (!lhs_descr) return std::unexpected(std::move(lhs_descr.error()));
    pmd->lhs = std::move(lhs_descr->result);
    pmd->lhs_loc = lhs_descr->expression->location;
    pmd->append_arg(pmd->lhs, pmd->lhs_loc);

    entity_signature const* usig = pmd->lhs.is_const_result ? nullptr : get_union_signature(env, pmd->lhs.type());
    if (usig) {
        pmd->lhs_is_union = true;
        pmd->lhs_fields.assign(usig->fields().begin(), usig->fields().end());
        pmd->lhs_is_enum_union = std::ranges::all_of(pmd->lhs_fields, [](field_descriptor const& fd) { return fd.is_const(); });
    } else {
        pmd->lhs_fields.push_back(to_field(pmd->lhs));
    }

    fields_type candidates;
    bool rhs_reachable = false;
    for (field_descriptor const& fd : pmd->lhs_fields) {
        auto truth = get_truth(ctx, call.expressions, fd, pmd->lhs_loc);
        if (!truth) return std::unexpected(std::move(truth.error()));
        if (truth->kind != truth_kind::never) candidates.push_back(fd);
        if (truth->kind != truth_kind::always) rhs_reachable = true;
        pmd->truths.push_back(std::move(*truth));
    }
    if (rhs_reachable) {
        if (auto err = resolve_rhs(call_session, *pmd); err) return std::unexpected(std::move(err));
        candidates.push_back(to_field(*pmd->rhs));
    }
    pmd->signature.result = make_result_field(env, candidates);
    return pmd;
}

std::expected<syntax_expression_result, error_storage>
logical_or_pattern::apply(fn_compiler_context& ctx, semantic::expression_list_t& el, functional_match_descriptor& amd) const
{
    environment& env = ctx.env();
    auto& md = static_cast<logical_match_descriptor&>(amd);
    field_descriptor const result_field = *md.signature.result;

    syntax_expression_result result{ .value_or_type = result_field.entity_id(), .is_const_result = result_field.is_const() };
    append_semantic_result(el, md.lhs, result);

    if (md.lhs.is_const_result && md.truths.front().kind != truth_kind::runtime) {
        if (md.rhs) append_semantic_result(el, *md.rhs, result);
        return result;
    }

    // Stack after the left operand: nothing for a constant, [value], or for a union [value, which] ([which] for a
    // union of constants only).
    uint16_t lhs_size = md.lhs.is_const_result ? 0 : 1;
    if (md.lhs_is_union && !md.lhs_is_enum_union) {
        env.push_back_expression(el, result.expressions, semantic::invoke_function{ env.get(builtin_eid::unfold) });
        lhs_size = 2;
    }

    // Runs `make_branch(index, branch)` for the active member of the union; `which` stays on the stack under what the
    // branch pushes.
    auto append_switch = [&](syntax_expression_result& dest, auto const& make_branch) -> error_storage {
        env.push_back_expression(el, dest.expressions, semantic::switch_t{});
        semantic::switch_t& sw = get<semantic::switch_t>(dest.expressions.back());
        sw.branches.resize(md.lhs_fields.size());
        for (size_t i = 0; i < md.lhs_fields.size(); ++i) {
            syntax_expression_result branch{ .is_const_result = false };
            if (auto err = make_branch(i, branch); err) return err;
            append_semantic_result_to_lazy_branch(env, el, branch, dest, sw.branches[i]);
        }
        return {};
    };
    auto push_union_value = [&](syntax_expression_result& branch) {
        env.push_back_expression(el, branch.expressions, semantic::push_by_offset{ .offset = 1, .base = semantic::push_by_base::stack_top });
    };

    // push the truth of the left operand
    if (md.lhs_is_union) {
        auto err = append_switch(result, [&](size_t i, syntax_expression_result& branch) -> error_storage {
            truth_descriptor& truth = md.truths[i];
            if (truth.kind != truth_kind::runtime) {
                push_bool(env, el, branch.expressions, truth.kind == truth_kind::always);
            } else {
                if (!md.lhs_fields[i].is_const()) push_union_value(branch);
                append_semantic_result(el, truth.expression, branch);
            }
            return {};
        });
        if (err) return std::unexpected(std::move(err));
    } else if (truth_descriptor& truth = md.truths.front(); truth.kind != truth_kind::runtime) {
        push_bool(env, el, result.expressions, truth.kind == truth_kind::always);
    } else {
        if (!md.lhs.is_const_result) env.push_back_expression(el, result.expressions, semantic::dup_stack_top{});
        append_semantic_result(el, truth.expression, result);
    }

    // true: the left operand is the result
    syntax_expression_result true_branch{ .is_const_result = false };
    auto append_lhs_value = [&](size_t i, syntax_expression_result& branch) -> error_storage {
        field_descriptor const& fd = md.lhs_fields[i];
        if (md.truths[i].kind == truth_kind::never) { // unreachable, only keeps the stack balanced
            if (md.lhs_is_union && !result_field.is_const()) {
                env.push_back_expression(el, branch.expressions, semantic::push_value{ smart_blob{} });
            }
            return {};
        }
        if (md.lhs_is_union && !fd.is_const()) push_union_value(branch);
        return append_value_to_branch(ctx, el, syntax_expression_result{ .value_or_type = fd.entity_id(), .is_const_result = fd.is_const() },
            md.lhs_loc, result_field, branch);
    };
    if (!md.lhs_is_union) {
        if (auto err = append_lhs_value(0, true_branch); err) return std::unexpected(std::move(err));
    } else if (result_field.is_const()) {
        env.push_back_expression(el, true_branch.expressions, semantic::truncate_values{ .count = lhs_size, .keep_back = 0 });
    } else {
        if (auto err = append_switch(true_branch, append_lhs_value); err) return std::unexpected(std::move(err));
        env.push_back_expression(el, true_branch.expressions, semantic::truncate_values{ .count = lhs_size, .keep_back = 1 });
    }

    // false: drop the left operand, evaluate the right one
    syntax_expression_result false_branch{ .is_const_result = false };
    if (lhs_size) {
        env.push_back_expression(el, false_branch.expressions, semantic::truncate_values{ .count = lhs_size, .keep_back = 0 });
    }
    if (md.rhs) {
        if (auto err = append_value_to_branch(ctx, el, std::move(*md.rhs), md.rhs_loc, result_field, false_branch); err) {
            return std::unexpected(std::move(err));
        }
    } else if (!result_field.is_const()) { // unreachable, only keeps the stack balanced
        env.push_back_expression(el, false_branch.expressions, semantic::push_value{ smart_blob{} });
    }

    append_conditional(env, el, true_branch, false_branch, result);
    return result;
}

} // namespace annium
