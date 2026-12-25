//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "semantic.hpp"

#include <algorithm>
#include <unordered_map>
#include <vector>

#include "ast/fn_compiler_context.hpp"
#include "annium/environment.hpp"

namespace annium {

void entity::visit(entity_visitor const& v) const
{
    v(*this);
}

entity_identifier entity::get_type() const noexcept
{
    if (auto const* psig = signature(); psig && psig->result) {
        return psig->result->entity_id();
    }
    return {};
}

std::ostream& entity::print_to(std::ostream& os, environment const&) const
{
    return os; // << "@E"sv << id().value;
}

std::ostream& signatured_entity::print_to(std::ostream& os, environment const& e) const
{
    entity_signature const& sgn = *signature();
    if (sgn.result && sgn.result->entity_id() == e.get(builtin_eid::typename_)) {
        os << "typename "sv;
    }
    return os << e.print(sgn);
    //return entity::print_to(os, e) << "<"sv << e.print(*signature()) << ">"sv;
}

void append_semantic_result(semantic::expression_list_t& el, syntax_expression_result& src, syntax_expression_result& dest)
{
    dest.branches_expressions = el.concat(dest.branches_expressions, src.branches_expressions);
    dest.expressions = el.concat(dest.expressions, src.expressions);
    dest.temporaries.insert(dest.temporaries.end(), src.temporaries.begin(), src.temporaries.end());
}

void append_semantic_result_to_branch(semantic::expression_list_t& el, syntax_expression_result& src, syntax_expression_result& dest, semantic::expression_span & dest_branch)
{
    dest.branches_expressions = el.concat(dest.branches_expressions, src.branches_expressions);
    dest.branches_expressions = el.concat(dest.branches_expressions, src.expressions);
    dest.temporaries.insert(dest.temporaries.end(), src.temporaries.begin(), src.temporaries.end());
    dest_branch = el.concat(dest_branch, src.expressions);
}

void append_semantic_result_to_lazy_branch(environment& e, semantic::expression_list_t& el, syntax_expression_result& src, syntax_expression_result& dest, semantic::expression_span& dest_branch)
{
    semantic::expression_span init;
    for (auto& [var, var_init] : src.temporaries) {
        if (!var_init) continue; // already only reserved
        init = el.concat(init, var_init);
        var_init = {};
        e.push_back_expression(el, init, semantic::set_local_variable::create(var));
        e.push_back_expression(el, init, semantic::truncate_values{ .count = 1, .keep_back = 0 });
    }
    src.expressions = el.concat(init, src.expressions);
    append_semantic_result_to_branch(el, src, dest, dest_branch);
}

void append_branch_semantic_result(semantic::expression_list_t& el, syntax_expression_result& src, syntax_expression_result& dest)
{
    dest.branches_expressions = el.concat(dest.branches_expressions, src.branches_expressions);
    dest.branches_expressions = el.concat(dest.branches_expressions, src.expressions);
    dest.temporaries.insert(dest.temporaries.end(), src.temporaries.begin(), src.temporaries.end());
}



namespace semantic {

// Copies the spans of one syntax_expression_result. Statements with branches (conditional_t, switch_t, ...) only point to
// their branches, whose entries belong to the branches_expressions of the same result: after all spans are copied,
// relink() turns these pointers from the entries of the source to their copies.
class expression_copier
{
    managed_expression_list& dest_;
    std::unordered_map<expression_entry const*, expression_entry*> copies_;
    std::vector<expression_entry*> parents_; // copies that have branches

    template <typename FT>
    static void for_each_branch(expression& e, FT const& ft)
    {
        std::visit([&ft]<typename T>(T& v) {
            if constexpr (std::is_same_v<T, expression_span>) {
                ft(v);
            } else if constexpr (std::is_same_v<T, conditional_t>) {
                ft(v.true_branch); ft(v.false_branch);
            } else if constexpr (std::is_same_v<T, switch_t>) {
                for (expression_span& branch : v.branches) ft(branch);
            } else if constexpr (std::is_same_v<T, not_empty_condition_t>) {
                ft(v.branch);
            } else if constexpr (std::is_same_v<T, loop_scope_t>) {
                ft(v.branch); ft(v.continue_branch);
            } else if constexpr (std::is_same_v<T, return_statement>) {
                ft(v.scope_deconstruction);
            } else if constexpr (std::is_same_v<T, yield_statement>) {
                ft(v.result);
            }
        }, e);
    }

public:
    inline explicit expression_copier(managed_expression_list& dest) noexcept : dest_{ dest } {}

    expression_span copy(expression_span src)
    {
        expression_span result;
        if (!src) return result;
        for (expression_entry* e = src.first;; e = static_cast<expression_entry*>(expression_list_t::next(*e))) {
            dest_.manager()->push_back_expression(dest_, expression{ e->value });
            expression_entry* copied = static_cast<expression_entry*>(&dest_.back_entry());
            if (!result.first) result.first = copied;
            result.second = copied;
            copies_.insert_or_assign(e, copied);
            bool has_branches = false;
            for_each_branch(copied->value, [&has_branches](expression_span const& sp) { has_branches = has_branches || sp; });
            if (has_branches) parents_.push_back(copied);
            if (e == src.second) break;
        }
        return result;
    }

    // `branches` is the copy of branches_expressions
    void relink(expression_span& branches)
    {
        for (size_t i = 0; i < parents_.size(); ++i) { // parents_ can grow
            for_each_branch(parents_[i]->value, [this, &branches](expression_span& sp) {
                if (!sp) return;
                auto first = copies_.find(sp.first), second = copies_.find(sp.second);
                if (first != copies_.end() && second != copies_.end()) {
                    sp = expression_span{ first->second, second->second };
                } else { // a branch that isn't listed in branches_expressions
                    sp = copy(sp);
                    branches = dest_.concat(branches, sp);
                }
            });
        }
    }
};

class managed_expression_result
{
public:
    mutable managed_expression_list store_el;
    small_vector<std::tuple<local_variable, semantic::expression_span>, 2> temporaries;
    semantic::expression_span branches_expressions;
    semantic::expression_span expressions;

    managed_expression_result(environment& e, expression_list_t& el, syntax_expression_result&& res) noexcept
        : store_el{ e }
        , branches_expressions{ std::move(res.branches_expressions) }
        , expressions{ std::move(res.expressions) }
    {
        store_el.splice_back(el, res.branches_expressions);

        temporaries.reserve(res.temporaries.size());
        for (auto const& tmp : res.temporaries) {
            temporaries.emplace_back(tmp);
            store_el.splice_back(el, get<1>(tmp));
        }

        store_el.splice_back(el, res.expressions);
    }

    managed_expression_result(managed_expression_result const& rhs)
        : store_el{ *rhs.store_el.manager() }
    {
        copy_expressions(rhs, store_el, *this);
    }

    // copies the expressions of `src` to `dest_el` and sets the spans of `dest` to them
    template <typename ResultT>
    static void copy_expressions(managed_expression_result const& src, managed_expression_list& dest_el, ResultT& dest)
    {
        expression_copier copier{ dest_el };
        dest.branches_expressions = copier.copy(src.branches_expressions);
        dest.temporaries.reserve(src.temporaries.size());
        for (auto const& [var, init] : src.temporaries) {
            dest.temporaries.emplace_back(var, copier.copy(init));
        }
        dest.expressions = copier.copy(src.expressions);
        copier.relink(dest.branches_expressions);
    }
};

class indirect_expression_result : public indirect
{
    std::unique_ptr<managed_expression_result> impl;

public:
    SONIA_POLYMORPHIC_CLONABLE_MOVABLE_IMPL(indirect_expression_result);

    inline indirect_expression_result(environment& e, expression_list_t& el, syntax_expression_result&& res)
        : impl{ std::make_unique<managed_expression_result>(e, el, std::move(res)) }
    {}

    inline indirect_expression_result(indirect_expression_result const& rhs)
        : impl{ std::make_unique<managed_expression_result>(*rhs.impl) }
    {}

    inline indirect_expression_result(indirect_expression_result&&) = default;

    inline indirect_expression_result& operator= (indirect_expression_result const&)
    {
        THROW_INTERNAL_ERROR("indirect_expression_list copy assignment");
    }

    inline indirect_expression_result& operator=(indirect_expression_result&&) = default;

    inline managed_expression_result const& operator*() const noexcept { return *impl; }
};

}

syntax_expression make_indirect_value(environment& e, semantic::expression_list_t & el, syntax_expression_result && res, resource_location loc)
{
    return syntax_expression {
        .location = std::move(loc),
        .value = indirect_value{
            .type = res.type(),
            .store = indirect_expression_store_t{ in_place_type<semantic::indirect_expression_result>, e, el, std::move(res) }
        }
    };
}

syntax_expression make_indirect_expression(environment& e, semantic::expression_list_t& el, syntax_expression_result&& res, resource_location loc)
{
    return syntax_expression{
        .location = std::move(loc),
        .value = indirect_expression{
            .value = res.value(),
            .store = indirect_expression_store_t{ in_place_type<semantic::indirect_expression_result>, e, el, std::move(res) }
        }
    };
}

syntax_expression_result retrieve_indirect(environment&e, semantic::expression_list_t& el, indirect_value const& iv)
{
    auto const* pel = dynamic_cast<semantic::indirect_expression_result const*>(iv.store.get_pointer());
    if (!pel) {
        THROW_INTERNAL_ERROR("retrieve_indirect_value : indirect_value unexpected store type");
    }

    syntax_expression_result result{
        .value_or_type = iv.type,
        .is_const_result = false
    };
    semantic::managed_expression_list tmp_el{ e };
    semantic::managed_expression_result const& mer = **pel;
    semantic::managed_expression_result::copy_expressions(mer, tmp_el, result);
    el.splice_back(tmp_el);
    return result;
}

syntax_expression_result retrieve_indirect(environment&e, semantic::expression_list_t& el, indirect_expression const& iv)
{
    auto const* pel = dynamic_cast<semantic::indirect_expression_result const*>(iv.store.get_pointer());
    if (!pel) {
        THROW_INTERNAL_ERROR("retrieve_indirect_value : indirect_value unexpected store type");
    }

    syntax_expression_result result{
        .value_or_type = iv.value,
        .is_const_result = true
    };
    semantic::managed_expression_list tmp_el{ e };
    semantic::managed_expression_result const& mer = **pel;
    semantic::managed_expression_result::copy_expressions(mer, tmp_el, result);
    el.splice_back(tmp_el);
    return result;
}

//vector_type_entity::vector_type_entity(environment& e, entity_identifier et) noexcept
//    : element_type{ et }
//    , sig_{ e.get(builtin_qnid::vector) }
//{
//    set_type(e.get(builtin_eid::typename_));
//    sig_.push_back(e.get(builtin_id::element), field_descriptor{ et, true });
//}
//
//bool vector_type_entity::equal(entity const& rhs) const noexcept
//{
//    if (vector_type_entity const* pr = dynamic_cast<vector_type_entity const*>(&rhs); pr) {
//        return pr->element_type == element_type;
//    }
//    return false;
//}
//
//size_t vector_type_entity::hash() const noexcept
//{
//    size_t seed = __COUNTER__;
//    hash_combine(seed, element_type);
//    return seed;
//}

//std::ostream& vector_type_entity::print_to(std::ostream& os, environment const& e) const
//{
//    return e.eregistry_get(get_type()).print_to(os << '[', e) << ']';
//}



#if 0
class type_mangler_visitor : static_visitor<qname_identifier>
{
    environment & e_;

    inline qname_identifier qnid(identifier id) const { return e_.fregistry().resolve(qname{ id }).id(); }
    inline qname_identifier qnid(string_view sv) const { return qnid(e_.slregistry().resolve(sv)); }

public:
    explicit type_mangler_visitor(environment& e) : e_{ e } {}

    //inline result_type operator()(annium_any_t) const { return qnid("any"sv); }
    //inline result_type operator()(annium_bool_t) const { return qnid("bool"sv); }
    //inline result_type operator()(annium_int_t) const { return qnid("int"sv); }
    //inline result_type operator()(annium_float_t) const { return qnid("float"sv); }
    //inline result_type operator()(annium_decimal_t) const { return qnid("decimal"sv); }
    //inline result_type operator()(annium_string_t) const { return qnid("string"sv); }
        
    inline result_type operator()(annium_object_t const& obj) const { 
        THROW_NOT_IMPLEMENTED_ERROR("type_mangler_visitor annium_object_t");
        //return obj.name();
    }

    inline result_type operator()(annium_fn_type_t const& fn) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
        /*
        apply_visitor(*this, fn.arg);
        ss << "->";
        apply_visitor(*this, fn.result);
        */
    }
    inline result_type operator()(annium_vector_t const& v) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
        /*
        ss << '[';
        apply_visitor(*this, v.type);
        ss << ']';
        */
    }
    inline result_type operator()(annium_array_t const& arr) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
        /*
        apply_visitor(*this, arr.type);
        ss << '[' << arr.size << ']';
        */
    }
    inline result_type operator()(annium_tuple_t const& tpl) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
        /*
        ss << '(';
        for (auto const& f : tpl.fields) {
            if (&f != &tpl.fields.front()) ss << ',';
            apply_visitor(*this, f);
        }
        ss << ')';
        */
    }
    inline result_type operator()(annium_bunion_t const& tpl) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
    }
    inline result_type operator()(annium_union_t const& tpl) const
    {
        THROW_NOT_IMPLEMENTED_ERROR();
        /*
        for (auto const& f : tpl.members) {
            if (&f != &tpl.members.front()) ss << "||";
            apply_visitor(*this, f);
        }
        */
    }
};
#endif

#if 0
void function_signature::setup(fn_compiler_context& ctx, parameter_woa_list_t & params)
{
    preliminary_type_visitor tqvis{ ctx };
    for (auto & parampair : params) {
        annium_type paramtype = apply_visitor(tqvis, parampair.type.value);
        if (!parampair.name.external_name) {
            position_parameters().emplace_back(paramtype);
        } else {
            //GLOBAL_LOG_INFO() << "APPEND param: " << ctx.env().print(parampair.name->id);
            named_parameters().emplace_back(*parampair.name.external_name, paramtype);
        }
    }
}


void function_signature::normilize(fn_compiler_context& ctx)
{
    std::sort(named_parameters().begin(), named_parameters().end(), [](auto const& l, auto const& r) {
        return std::get<0>(l) < std::get<0>(r);
    });
    //GLOBAL_LOG_INFO() << "---------->";
    //for (auto k = named_parameters.begin(); k != named_parameters.end(); ++k) {
    //    GLOBAL_LOG_INFO() << "LIST param: " << ctx.env().print(std::get<0>(*k).id);
    //}
    //GLOBAL_LOG_INFO() << "<----------";
    for (auto it = named_parameters().begin(), eit = named_parameters().end();;) {
        auto fit = std::adjacent_find(it, eit, [](auto const& l, auto const& r) {
            return std::get<0>(l) == std::get<0>(r);
        });
        if (fit == eit) break;
        auto dupit = fit; ++dupit;
        if (std::get<1>(*fit) != std::get<1>(*dupit)) [[unlikely]] {
            auto const& loc = std::get<0>(*dupit).location;
            auto const& origloc = std::get<0>(*fit).location;
            // "parameter redefinition"sv
            throw exception(ctx.env().print(identifier_redefinition_error{ std::get<0>(*fit), origloc }));
        } // else skip identical
        it = dupit;
    }
    
    // now remove identical parameters
    auto it = std::unique(named_parameters().begin(), named_parameters().end(), [](auto const& l, auto const& r) {
        return std::get<0>(l) == std::get<0>(r);
    });
    named_parameters().erase(it, named_parameters().end());
    
    // recover sort order
    std::sort(named_parameters().begin(), named_parameters().end(), [](auto const& l, auto const& r) {
        return std::get<0>(l) < std::get<0>(r);
    });
}

//void function_signature::build_symbol(environment& e, symbol& s)
//{
//    THROW_NOT_IMPLEMENTED_ERROR("function_signature::build_symbol");
//}

void function_signature::build_mangled_id(environment& e)
{
    type_mangler_visitor vis{ e };

    std::vector<qname_identifier> ps;

    for (annium_type const& postp : position_parameters()) {
        ps.emplace_back(apply_visitor(vis, postp));
    }
    for (auto const& [aname, tp] : named_parameters()) {
        ps.emplace_back(e.qnregistry().resolve(qname{ aname.value }));
        ps.emplace_back(apply_visitor(vis, tp));
    }
    mangled_id = e.piregistry().resolve(ps);
}


annium_type make_union_type(annium_type arg0, annium_type const* parg1)
{
    if (!parg1) return arg0;
    annium_union_t result;
    if (annium_union_t const* pu1 = get<annium_union_t>(parg1); pu1) {
        result = *pu1;
    } else {
        result.append(*parg1);
    }
    result.append(std::move(arg0));
    if (result.size() == 1) {
        return *result.begin();
    } else {
        return result;
    }
}

annium_type operator|| (annium_type const& l, annium_type const& r)
{
    annium_union_t result;
    if (annium_union_t const* pu1 = get<annium_union_t>(&l); pu1) {
        result = *pu1;
    } else if (annium_bunion_t const* pbu1 = get<annium_bunion_t>(&l); pbu1) {
        result.append(pbu1->true_type);
        result.append(pbu1->false_type);
    } else {
        result.append(l);
    }
    if (annium_bunion_t const* pbu2 = get<annium_bunion_t>(&l); pbu2) {
        result.append(pbu2->true_type);
        result.append(pbu2->false_type);
    } else {
        result.append(r);
    }
    if (result.size() == 1) {
        return *result.begin();
    } else {
        return result;
    }
}

struct union_type_remove_visitor : static_visitor<bool>
{
    annium_union_t& res;
    explicit union_type_remove_visitor(annium_union_t& r) : res{ r } {}
    using basic_type = annium_union_t::basic_type;

    //bool operator()(annium_bool_t const&) const { res.basic_members &= ~(uint16_t)basic_type::bool_e; return true; }
    //bool operator()(annium_int_t const&) const { res.basic_members &= ~(uint16_t)basic_type::int_e; return true; }
    //bool operator()(annium_float_t const&) const { res.basic_members &= ~(uint16_t)basic_type::float_e; return true; }
    //bool operator()(annium_decimal_t const&) const { res.basic_members &= ~(uint16_t)basic_type::decimal_e; return true; }
    //bool operator()(annium_string_t const&) const { res.basic_members &= ~(uint16_t)basic_type::string_e; return true; }
    bool operator()(annium_tuple_t const& t) const
    {
        if (!t.empty()) return false;
        res.basic_members &= ~(uint16_t)basic_type::nil_e;
        return true;
    }

    template <typename T>
    bool operator()(T const& t) const { return false; }
};

annium_type operator- (annium_union_t const& l, annium_type const& r)
{
    annium_union_t result = l;
    if (!apply_visitor(union_type_remove_visitor{ result }, r)) {
        auto it = std::lower_bound(result.other_members.begin(), result.other_members.end(), annium_type{ r });
        if (it != result.other_members.end() && *it == r) {
            result.other_members.erase(it);
        }
    }
    if (result.size() == 1) {
        return *result.begin();
    } else {
        return result;
    }
}
#endif
}
