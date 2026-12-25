//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "functional.hpp"

#include "annium/ast/fn_compiler_context.hpp"

#include "annium/entities/prepared_call.hpp"
#include "annium/entities/literals/literal_entity.hpp"

#include "annium/errors/function_call_match_error.hpp"
#include "annium/errors/pattern_match_error.hpp"
#include "annium/errors/circular_dependency_error.hpp"
#include "annium/errors/identifier_redefinition_error.hpp"

namespace annium {

#if 0
void functional_binding_set::reset() noexcept
{
    binding_.clear();
    binding_names_.clear();
}

functional_binding::value_type const* functional_binding_set::lookup(identifier id, resource_location const** ppl) const noexcept
{
    auto it = std::lower_bound(binding_names_.begin(), binding_names_.end(), id);
    if (it == binding_names_.end() || *it != id) return nullptr;
    if (ppl) *ppl = &binding_locations_[it - binding_names_.begin()];
    return &binding_[it - binding_names_.begin()];
}

void functional_binding_set::emplace_back(annotated_identifier id, value_type value)
{
    auto it = std::lower_bound(binding_names_.begin(), binding_names_.end(), id.value);
    if (it == binding_names_.end() || *it != id.value) {
        if (local_variable* pvar = get_if<local_variable>(&value); pvar) {
#ifdef SONIA_LANG_DEBUG
            pvar->debug_name = id;
#endif
            BOOST_ASSERT(pvar->type);
            ++bound_variables_count_;
        }
        it = binding_names_.emplace(it, id.value);
        auto pos = it - binding_names_.begin();
        binding_locations_.emplace(binding_locations_.begin() + pos, id.location);
        /*return */ binding_.emplace(binding_.begin() + pos, std::move(value));
    } else {
        THROW_INTERNAL_ERROR("functional_binding_set::emplace_back duplicate binding");
        //for (++it; it != binding_names_.end() && *it == id; ++it);
        //binding_.emplace(binding_.begin() + (it - binding_names_.begin()), std::move(value));
    }
}

#endif

//void parameter_match_result::append_result(entity_identifier r, se_iterator before_start_it, semantic::expression_list_t& exprs)
//{
//    results.emplace_back(r, semantic::expression_span{});
//    if (exprs) {
//        auto& el = results.back().second;
//        if (before_start_it == exprs.end()) {
//            el = exprs; // semantic::expression_span{ exprs };
//        } else {
//            ++before_start_it;
//            if (before_start_it != exprs.end()) {
//                //semantic::expression_entry* b = static_cast<semantic::expression_entry*>(&*before_start_it.base());
//                //semantic::expression_entry* e = static_cast<semantic::expression_entry*>(&exprs.back_entry());
//                semantic::expression_entry_type* b = &*before_start_it.base();
//                semantic::expression_entry_type* e = &exprs.back_entry();
//                el = semantic::expression_span{ b, e };
//                //el = semantic::expression_span{ &*before_start_it.base(), &exprs.back_entry() };
//            }
//        }
//    }
//}

//void parameter_match_result::append_result(entity_identifier type, semantic::expression_span sp)
//{
//    results.emplace_back(syntax_expression_result{ .expressions = std::move(sp), .value_or_type = type, .is_const_result = false });
//}
//
//void parameter_match_result::append_const_result(entity_identifier value, semantic::expression_span sp)
//{
//    results.emplace_back(syntax_expression_result{ .expressions = std::move(sp), .value_or_type = value, .is_const_result = true });
//}

//void parameter_match_result::set_constexpr(bool ce_val)
//{
//    if (mod == (uint8_t)modifier::undefined) {
//        mod = (uint8_t)(ce_val ? modifier::is_constexpr : modifier::is_expr);
//    } else if (ce_val) {
//        BOOST_ASSERT(!(mod & (uint8_t)modifier::is_expr));
//        mod |= (uint8_t)modifier::is_constexpr;
//    } else {
//        BOOST_ASSERT(!(mod & (uint8_t)modifier::is_constexpr));
//        mod |= (uint8_t)modifier::is_expr;
//    }
//}
//
//void parameter_match_result::set_variadic(bool v_val)
//{
//    if (mod == (uint8_t)modifier::undefined) {
//        mod = (uint8_t)(v_val ? modifier::is_variadic : modifier::is_uniadic);
//    } else if (v_val) {
//        BOOST_ASSERT(!(mod & (uint8_t)modifier::is_uniadic));
//        mod |= (uint8_t)modifier::is_variadic;
//    } else {
//        BOOST_ASSERT(!(mod & (uint8_t)modifier::is_variadic));
//        mod |= (uint8_t)modifier::is_uniadic;
//    }
//}

//void functional_match_descriptor::do_prepare_range(se_cont_iterator& it_before, semantic::managed_expression_list const& exprs, optional<se_rng_t> & rng)
//{
//    if (!exprs) {
//        rng.emplace(exprs.begin(), exprs.end());
//    } else {
//        rng.emplace(it_before, exprs.last());
//        if (rng->first != exprs.end()) ++rng->first;
//        else rng->first = exprs.begin();
//        it_before = rng->second;
//    }
//}

functional_match_descriptor::functional_match_descriptor(prepared_call const& pcall) noexcept
    : signature{ pcall.functional_id() }
    , call_location{ pcall.location }
{}

#if 0
semantic::expression_span functional_match_descriptor::merge_void_spans(semantic::expression_list_t& el) noexcept
{
    semantic::expression_span result;
    auto bit = arguments_auxiliary_expressions.begin(), eit = arguments_auxiliary_expressions.end();
    if (bit == eit) return result;
    result = *bit; ++bit;
    for (; bit != eit; ++bit) {
        result = el.concat(result, *bit);
    }
    return result;
}


parameter_match_result& functional_match_descriptor::push_match_result(identifier param_name)
{
    pmrs_.emplace_back(param_name, nullptr);
    return get<1>(pmrs_.back());
}

parameter_match_result& functional_match_descriptor::get_match_result(identifier param_name)
{
    BOOST_ASSERT(param_name);
    auto nmr_it = std::lower_bound(named_matches_.begin(), named_matches_.end(), param_name, tuple_1st_element_comparator{});
    if (nmr_it != named_matches_.end() && get<0>(**nmr_it) == param_name) {
        return get<1>(**nmr_it);
    }
    pmrs_.emplace_back(param_name, nullptr);
    mr_pair_t& res = pmrs_.back();
    named_matches_.emplace(nmr_it, &res);
    return get<1>(res);
}

parameter_match_result& functional_match_descriptor::get_match_result(size_t pos)
{
    while (positional_matches_.size() <= pos) {
        pmrs_.emplace_back();
        positional_matches_.push_back(&get<1>(pmrs_.back()));
    }
    return *positional_matches_[pos];
}


entity_signature functional_match_descriptor::build_signature(environment & e, qname_identifier name)
{
    entity_signature sig{ std::move(name) };
    for (mr_pair_t & pair : pmrs_) {
        parameter_match_result& pmr = get<1>(pair);
        //BOOST_ASSERT(pmr.results.size() == 1);
        //syntax_expression_result const& er = pmr.results.front();
        if (identifier name = get<0>(pair)) {
            for (auto const& er : pmr.results) {
                sig.emplace_back(name, er.value_or_type, er.is_const_result);
            }
        } else {
            for (auto const& er : pmr.results) {
                sig.emplace_back(er.value_or_type, er.is_const_result);
            }
        }
    }
    if (result.entity_id()) {
        sig.result = result;
    }
    return sig;
}

void functional_match_descriptor::reset() noexcept
{
    positional_matches_.clear();
    named_matches_.clear();
    pmrs_.clear();
    bindings.reset();
    //call_expressions.clear();
    signature.result.reset();
}
#endif

//void functional_match_descriptor::push_named_argument_expressions(identifier argid, se_cont_iterator& it_before, semantic::managed_expression_list const& exprs)
//{
//    optional<se_rng_t> rng;
//    do_prepare_range(it_before, exprs, rng);
//    
//    auto nait = std::lower_bound(named_arguments.begin(), named_arguments.end(), argid, [](auto const& pair, identifier id) { return pair.first < id; });
//    if (nait == named_arguments.end() || nait->first != argid) {
//        named_arguments.emplace(nait, argid, std::initializer_list{ *rng });
//    } else {
//        nait->second.emplace_back(std::move(*rng));
//    }
//}

//void functional_match_descriptor::push_unnamed_argument_expressions(size_t argnum, se_cont_iterator& it_before, semantic::managed_expression_list const& exprs)
//{
//    optional<se_rng_t> rng;
//    do_prepare_range(it_before, exprs, rng);
//    
//    if (unnamed_arguments.size() <= argnum) {
//        unnamed_arguments.resize(argnum + 1);
//    }
//    unnamed_arguments[argnum].emplace_back(std::move(*rng));
//}
//
//span<const functional_match_descriptor::se_rng_t> functional_match_descriptor::get_named_arguments(identifier argid) const noexcept
//{
//    auto nait = std::lower_bound(named_arguments.begin(), named_arguments.end(), argid, [](auto const& pair, identifier id) { return pair.first < id; });
//    if (nait == named_arguments.end() || nait->first != argid) [[unlikely]] return {};
//    return nait->second;
//}
//
//span<const functional_match_descriptor::se_rng_t> functional_match_descriptor::get_position_arguments(size_t pos) const noexcept
//{
//    if (unnamed_arguments.size() <= pos) [[unlikely]] return {};
//    return unnamed_arguments[pos];
//}

std::variant<entity_identifier, functional_variable> functional::default_entity(fn_compiler_context& ctx) const
{
    unique_lock lock{ default_entity_mtx_ };
    return visit([this, &ctx, &lock](auto&& v) -> std::variant<entity_identifier, functional_variable> {
        if constexpr (std::is_same_v<std::decay_t<decltype(v)>, annotated_entity_identifier>) {
            if (!v.value) {
                // if default entity is not defined, return qname entity of this functional
                return ctx.env().make_qname_entity(name()).id;
            }
            return v.value;
        } else if constexpr (std::is_same_v<std::decay_t<decltype(v)>, shared_ptr<entity_resolver>>) {
            shared_ptr<entity_resolver> rslv = v;
            lock.unlock();
            return do_resolver(ctx, *rslv);
        } else {
            static_assert(std::is_same_v<std::decay_t<decltype(v)>, functional_variable>);
            return v;
        }
    }, default_result_);
}

entity_identifier functional::do_resolver(fn_compiler_context & ctx, entity_resolver& resolver) const
{
    sonia::lang::compiler_task_tracer::task_guard tg = ctx.try_lock_task(qname_task_id{ id_ });
    if (!tg) {
        throw circular_dependency_error(make_error<basic_general_error>(resolver.location(), "resolving name"sv, id_));
    }

    {
        lock_guard lock{ default_entity_mtx_ };
        if (auto * p = get_if<annotated_entity_identifier>(&default_result_); p) return p->value;
    }
        
    auto deid = resolver.const_resolve(ctx);
    if (!deid) deid.error()->rethrow(ctx.env());
    {
        lock_guard lock{ default_entity_mtx_ };
        default_result_ = annotated_entity_identifier{ *deid, resolver.location() };
    }

    return *deid;
}

template <typename RT>
inline void functional::set_default_result(RT e, resource_location(*location_retriever)(RT const&))
{
    lock_guard lock{ default_entity_mtx_ };
    visit([this, e_location = location_retriever(e)](auto&& v) {
        if constexpr (std::is_same_v<std::decay_t<decltype(v)>, annotated_entity_identifier>) {
            if (!v) return;
            throw identifier_redefinition_error(annotated_qname_identifier{ id(), e_location }, v.location);
        } else if constexpr (std::is_same_v<std::decay_t<decltype(v)>, shared_ptr<entity_resolver>>) {
            throw identifier_redefinition_error(annotated_qname_identifier{ id(), e_location }, v->location());
        } else {
            static_assert(std::is_same_v<std::decay_t<decltype(v)>, functional_variable>);
            throw identifier_redefinition_error(annotated_qname_identifier{ id(), e_location }, v.name.location);
        }
    }, default_result_);
    default_result_ = std::move(e);
}

void functional::set_default_entity(annotated_entity_identifier e)
{
    set_default_result<annotated_entity_identifier>(std::move(e), [](auto const& e) { return e.location; });
}

void functional::replace_default_entity(annotated_entity_identifier e)
{
    lock_guard lock{ default_entity_mtx_ };
    default_result_ = std::move(e);
}

void functional::set_default_entity(shared_ptr<entity_resolver> e)
{
    set_default_result<shared_ptr<entity_resolver>>(std::move(e), [](auto const& e) { return e->location(); });
}

void functional::set_default_result(functional_variable fv)
{
    set_default_result<functional_variable>(std::move(fv), [](auto const& fv) { return fv.name.location; });
}

struct expression_stack_checker
{
#ifndef NDEBUG
    size_t branch_count;
    //size_t brach_size;

    inline expression_stack_checker(fn_compiler_context& ctx) noexcept
        : branch_count{ ctx.expressions_branch() } //, brach_size{ ctx.expressions().size() }
    {}
    
    inline bool check(fn_compiler_context& ctx) noexcept
    {
        return branch_count == ctx.expressions_branch();//&& brach_size == ctx.expressions().size();
    }
#else
    inline expression_stack_checker(fn_compiler_context&) noexcept {}
    inline bool check(fn_compiler_context&) noexcept { return true; }
#endif
};

void functional::push(shared_ptr<pattern> p)
{
    // patterns_ is kept sorted by weight descending
    // find insertion point based on weight using binary search
    auto it = std::lower_bound(patterns_.begin(), patterns_.end(), p,
        [](auto const& a, auto const& b) {
            return a->weight > b->weight;
        });
    patterns_.emplace(it, std::move(p));
}

std::expected<functional::match, error_storage> functional::find(
    fn_compiler_context& ctx,
    syntax_expression_result* capture_result, // optional, nullptr if not needed
    resource_location const& call_location,
    span<const opt_named_expression_t> const& call_args,
    semantic::expression_list_t& ael,
    expected_result_t const& expected_result) const
{
    using alternative_t = std::pair<pattern const*, functional_match_descriptor_ptr>;
    small_vector<alternative_t, 2> alternatives;

    expression_stack_checker expr_stack_state{ ctx };

    prepared_call pcall{ ctx, this, call_args, call_location, ael };
    if (auto err = pcall.prepare(); err) return std::unexpected(std::move(err));

    alt_error err;
    
    for (auto const& p : patterns_) {
        if (!alternatives.empty() && alternatives.front().first->weight > p->weight) {
            break; // since patterns are sorted by weight descending
        }
        
        auto match_descriptor = p->try_match(ctx, pcall, expected_result);

        BOOST_ASSERT(expr_stack_state.check(ctx));

        if (!match_descriptor) {
            if (alternatives.empty()) { // no need to store errors if a match exists
                //err.alternatives.emplace_back(
                //    make_error<function_call_match_error>(annotated_qname_identifier{ id_, call.location() }, sig, std::move(optres))
                //);
                err.alternatives.emplace_back(make_error<pattern_match_error>(*p, std::move(match_descriptor.error())));
            }
        } else {
            if (alternatives.empty()) {
                alternatives.emplace_back(p.get(), std::move(*match_descriptor));
                continue;
            } else {
                auto cmp = alternatives.front().second->penalty <=> (**match_descriptor).penalty;
                if (cmp == std::strong_ordering::greater) {
                    alternatives.clear();
                    alternatives.emplace_back(p.get(), std::move(*match_descriptor));
                } else if (cmp == std::strong_ordering::equal) {
                    alternatives.emplace_back(p.get(), std::move(*match_descriptor));
                } // else skip more penalized alternative
            }
        }
    }

    if (alternatives.empty()) {
        if (err.alternatives.empty()) {
            return std::unexpected(make_error<function_call_match_error>(annotated_qname_identifier{ id_, call_location }, nullptr));
        }
        // Every alternative in `err` is a pattern_match_error located at its own candidate's
        // *declaration* (see pattern_match_error::location()) -- none of them carries the call
        // site. Without a wrapper frame anchored at call_location, the printed "required by"
        // chain never points back to where the offending call was actually written, leaving the
        // reader to guess which call caused the failure (see BUGFIXES.md).
        error_storage cause;
        if (err.alternatives.size() == 1) {
            // With only one candidate, pattern_match_error's own frame (the declaration's
            // location plus its printed signature, e.g. an unreadable internal placeholder like
            // `($rr $0: CALL(ref)(args), delta: i32)->auto`) disambiguates nothing -- there was
            // never anything to disambiguate between. It's pure noise once the call-site frame
            // below and the leaf error's own (already-in-that-declaration) location are present,
            // so unwrap it and keep only its cause. Multi-candidate failures still go through
            // the alt_error branch below, where each pattern_match_error's declaration/signature
            // is exactly what tells overloads apart.
            cause = err.alternatives.front()->cause();
        } else {
            cause = make_error<alt_error>(std::move(err));
        }
        return std::unexpected(append_cause(
            make_error<basic_general_error>(call_location, "can't match the function call"sv, id_),
            std::move(cause)));
    }
    if (alternatives.size() > 1) {
        std::vector<ambiguity_error::alternative> as;
        for (alternative_t const& a : alternatives) {
            std::ostringstream ss;
            get<0>(a)->print(ctx.env(), ss);
            as.emplace_back(get<0>(a)->location, ss.str(), get<1>(a)->signature);
        }
        return std::unexpected(make_error<ambiguity_error>(annotated_qname_identifier{ id_, call_location }, std::move(as)));
    }
    auto [ptrn, md] = alternatives.front();
    syntax_expression_result pre_ser;
    if (capture_result) {
        append_semantic_result(ael, *capture_result, pre_ser);
    }
    pcall.export_auxiliaries(pre_ser);
    return match{ ptrn, ael, std::move(pre_ser), std::move(md) };
}

//error_storage functional::pattern::apply(fn_compiler_context& ctx, functional_match_descriptor& md) const
//{
//    auto res = apply(ctx, md);
//    if (!res) return std::move(res.error());
//
//    return apply_visitor(make_functional_visitor<error_storage>([&ctx, &md](auto && eid_or_el) -> error_storage {
//        if constexpr (std::is_same_v<std::decay_t<decltype(eid_or_el)>, entity_identifier>) {
//            ctx.append_expression(semantic::push_value{ eid_or_el });
//            entity const& e = ctx.env().eregistry_get(eid_or_el);
//            //if (e.get_type() == ctx.env().get(builtin_eid::typename_)) {
//            //  ctx.context_type = eid_or_el;
//            //} else {
//                ctx.context_type = e.get_type();
//            //}
//        } else {
//            ctx.expressions().splice_back(eid_or_el);
//        }
//        return error_storage{};
//    }), *res);
//}

//std::expected<entity_identifier, error_storage> functional::pattern::const_apply(fn_compiler_context& ctx, functional_match_descriptor& md) const
//{
//    auto res = apply(ctx, md);
//    if (!res) return std::unexpected(res.error());
//    using result_t = std::expected<entity_identifier, error_storage>;
//    return apply_visitor(make_functional_visitor<result_t>([&ctx](auto & v) -> result_t {
//        if constexpr (std::is_same_v<entity_identifier, std::decay_t<decltype(v)>>) {
//            return v;
//        } else {
//            if (ctx.context_type == ctx.env().get(builtin_eid::void_)) {
//                BOOST_ASSERT(v.empty());
//                return ctx.context_type;
//            }
//            THROW_NOT_IMPLEMENTED_ERROR("ct_expression_visitor::operator()(opt_named_syntax_expression_list_t const&)");
//        }
//    }), *res);
//}

std::expected<syntax_expression_result, error_storage>
functional::match::apply(fn_compiler_context& ctx)
{
    auto r = ptrn_->apply(ctx, expressions, *md_);
    if (r) {
        if (!pre_ser.temporaries.empty()) {
            r->temporaries.insert(r->temporaries.begin(), pre_ser.temporaries.begin(), pre_ser.temporaries.end());
        }
        r->branches_expressions = expressions.concat(pre_ser.branches_expressions, r->branches_expressions);
        if (r->expressions && pre_ser.expressions) {
            r->expressions = expressions.concat(pre_ser.expressions, r->expressions);
        }
    }
    return r;
}

}
