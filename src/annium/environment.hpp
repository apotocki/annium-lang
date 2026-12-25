//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <fstream>
#include <unordered_set>

#include <boost/preprocessor/seq/for_each.hpp>
#include <boost/preprocessor/seq/for_each_i.hpp>
#include <boost/preprocessor/tuple/elem.hpp>

#include "sonia/filesystem.hpp"
#include "sonia/exceptions.hpp"

#include "sonia/utility/lang/utility.hpp"
#include "sonia/utility/lang/identifier_builder.hpp"
#include "sonia/utility/lang/string_literal_registry.hpp"
#include "sonia/utility/lang/parameterized_identifier_registry.hpp"
#include "sonia/utility/lang/qname_registry.hpp"
#include "sonia/utility/lang/entity_registry.hpp"
#include "sonia/utility/lang/compiler.hpp"

#include "dataforge/unicode/utf.hpp"
#include "dataforge/quark_push_iterator.hpp"

#include "annium/semantic.hpp"
#include "annium/vm/run_chain.hpp"
#include "annium/entities/variable_entity.hpp"
#include "annium/functional/functional.hpp"
#include "annium/functional/functional_registry.hpp"

#include "annium/ast/ast_resource.hpp"

#include "annium/vm/asm_builder.hpp"

namespace annium {

class virtual_stack_machine;

namespace vm { class context; }

class builtin_fn_pattern;

class arena;

#define ANNIUM_BUILTIN_ID_SEQ              \
    ((location, "location"sv))             \
    ((call_location, "__call_location"sv)) \
    ((call_wants_reference, "__call_wants_reference"sv)) \
    ((type, "__type"sv))                   \
    ((to, "to"sv))                         \
    ((self, "self"sv))                     \
    ((size, "size"sv))                     \
    ((which, "which"sv))                   \
    ((of, "of"sv))                         \
    ((from_iterator, "from_iterator"sv))   \
    ((property, "property"sv))             \
    ((method, "method"sv))                 \
    ((object, "object"sv))                 \
    ((mask, "mask"sv))                     \
    ((visitor, "visitor"sv))               \
    ((numargs, "$$"sv))                    \
    ((init, "init"sv))                     \
    ((result_wants_reference, "__result_wants_reference"sv))

#define ANNIUM_BUILTIN_QNAMES_SEQ          \
    ((fn, "__fn"sv))                       \
    ((idfn, "__id"sv))                     \
    ((deref, "*"sv))                       \
    ((ellipsis, "..."sv))                  \
    ((error, "error"sv))                   \
    ((assert, "assert"sv))                 \
    ((typename_, "typename"sv))            \
    ((tuple, "tuple"sv))                   \
    ((tuple_project, "tuple_project"sv))   \
    ((array, "array"sv))                   \
    ((ref, "ref"sv))                       \
    ((rebind, "rebind"sv))                 \
    ((deref_call, "deref_call"sv))         \
    ((function, "function"sv))             \
    ((functor, "functor"sv))               \
    ((data, "data"sv))                     \
    ((identifier, "__identifier"sv))       \
    ((qname, "__qname"sv))                 \
    ((object, "object"sv))                 \
    ((callable, "callable"sv))             \
    ((string, "string"sv))                 \
    ((f16, "f16"sv))                       \
    ((f32, "f32"sv))                       \
    ((f64, "f64"sv))                       \
    ((decimal, "decimal"sv))               \
    ((i8, "i8"sv))                         \
    ((u8, "u8"sv))                         \
    ((i16, "i16"sv))                       \
    ((u16, "u16"sv))                       \
    ((i32,  "i32"sv))                      \
    ((u32, "u32"sv))                       \
    ((i64,  "i64"sv))                      \
    ((u64, "u64"sv))                       \
    ((integer, "integer"sv))               \
    ((boolean, "bool"sv))                  \
    ((any, "any"sv))                       \
    ((union_, "union"sv))                  \
    ((size, "size"sv))                     \
    ((typeof, "typeof"sv))                 \
    ((make_tuple, "make_tuple"sv))         \
    ((make_array, "make_array"sv))         \
    ((iterator, "iterator"sv))             \
    ((has_next, "has_next"sv))             \
    ((next, "next"sv))                     \
    ((new_, "new"sv))                      \
    ((init, "init"sv))                     \
    ((eq, "equal"sv))                      \
    ((ne, "not_equal"sv))                  \
    ((less, "less"sv))                     \
    ((less_eq, "less_eq"sv))               \
    ((greater, "greater"sv))               \
    ((greater_eq, "greater_eq"sv))         \
    ((plus, "__plus"))                     \
    ((minus, "__minus"))                   \
    ((multiply, "__multiply"))             \
    ((divide, "__divide"))                 \
    ((modulo, "__modulo"))                 \
    ((bit_or, "__bit_or"))                 \
    ((bit_and, "__bit_and"))               \
    ((bit_xor, "__bit_xor"))               \
    ((shift_left, "__shift_left"))         \
    ((shift_right, "__shift_right"))       \
    ((logical_not, "logical_not"))         \
    ((logical_and, "__and"))               \
    ((logical_or, "__or"))                 \
    ((implicit_cast, "implicit_cast"sv))   \
    ((runtime_cast, "runtime_cast"sv))     \
    ((reinterpret, "reinterpret"sv))       \
    ((get, "get"sv))                       \
    ((set, "set"sv))                       \
    ((invoke, "invoke"sv))                 \
    ((head, "head"sv))                     \
    ((tail, "tail"sv))                     \
    ((to_string, "to_string"sv))           \
    ((to_integer, "to_integer"sv))         \
    ((string_concat, "concat"sv))          \
    ((is_const, "is_const"sv))             \
    ((apply, "apply"sv))                   \
    ((empty, "empty"sv))                   \
    ((is_struct, "is_struct"sv))           \
    ((tuple_of, "tuple_of"sv))             \
    ((numeric, "numeric"sv))

//((enum_, "enum"sv))                  

#define ANNIUM_PRINT_TYPE_ENUM(r, data, i, elem) BOOST_PP_TUPLE_ELEM(2, 0, elem),

enum class builtin_id : size_t
{
    BOOST_PP_SEQ_FOR_EACH_I(ANNIUM_PRINT_TYPE_ENUM, _, ANNIUM_BUILTIN_ID_SEQ)
    eof_builtin_id_value
};

enum class builtin_qnid : size_t
{
    BOOST_PP_SEQ_FOR_EACH_I(ANNIUM_PRINT_TYPE_ENUM, _, ANNIUM_BUILTIN_QNAMES_SEQ)
    eof_builtin_qnids_value
};

#undef ANNIUM_PRINT_TYPE_ENUM

// for these types we have builtin_eid == entity_identifier.value
#define ANNIUM_BUILTIN_TYPES_SEQ \
    (boolean)                  \
    (integer)                  \
    (decimal)                  \
    (string)                   \
    (any)                      \
    (i8)                       \
    (u8)                       \
    (i16)                      \
    (u16)                      \
    (i32)                      \
    (u32)                      \
    (i64)                      \
    (u64)                      \
    (f16)                      \
    (f32)                      \
    (f64)                      

#define ANNIUM_PRINT_BUILTINTYPE_ENUM(r, data, elem) elem,

enum class builtin_eid : entity_identifier::value_type
{
    typename_ = 1,
    BOOST_PP_SEQ_FOR_EACH(ANNIUM_PRINT_BUILTINTYPE_ENUM, _, ANNIUM_BUILTIN_TYPES_SEQ)
    void_type, // empty tuple type: tuple()
    void_, // constexpr literal of empty tuple type
    object, callable,
    true_, false_, identifier, qname,
    get_frame_stack_height, // builtin ::__get_frame_stack_height(level)-> integer
    create_callable, // builtin ::__create_callable(@callable, $argcount: u64, $is_void: bool)-> callable
    invoke_callable, // builtin ::__invoke_callable(runtime @callable, runtime any ..., $argcount: runtime integer)-> any
    extern_invoke, // same builtin as __extern_invoke(runtime string, runtime ..., runtime u32)~>$R -- resolved by name in the hosting environment at runtime
    extern_invoke_void, // same builtin as __extern_invoke(runtime string, runtime ..., runtime u32)~>() -- void counterpart of extern_invoke
    arrayify, // builtin ::arrayify(...)->array
    unfold, // builtin ::unfold(:array(...))
    array_tail, // builtin ::array_tail(array)-> array
    array_at, // builtin ::array_at(array, index)-> elementT
    array_set_at, // builtin ::array_set_at(array, index, value)-> void
    equal, // builtin ::equal(a, b)-> boolean
    less, // builtin ::less(a, b)-> boolean
    assert, // builtin ::assert(condition, message)-> void 
    error, // builtin ::__error(message)-> void
    string_empty, // builtin ::empty(runtime string)-> bool
    string_size, // builtin ::size(runtime string)-> integer
    to_string, // builtin ::to_string(value)-> string
    to_integer, // builtin ::to_integer(value)-> integer
    int2dec, // builtin ::int2dec(value: integer)-> decimal
    logical_not, // builtin ::logical_not(value)-> valueT
    unary_minus, // builtin ::unary_minus(value) -> valueT
    concat, // builtin ::concat(string ...)-> string
    isubtract,
    add_numeric, // builtin ::__plus_numeric(runtime, runtime) -- generic numeric addition, see numeric_literal_plus_pattern
    subtract_numeric, // builtin ::__minus_numeric(runtime, runtime) -- generic numeric subtraction, see numeric_literal_minus_pattern
    multiply_numeric, // builtin ::__mul_numeric(runtime, runtime) -- generic numeric multiplication, see numeric_literal_mul_pattern
    divide_numeric, // builtin ::__div_numeric(runtime, runtime) -- generic numeric division, see numeric_literal_div_pattern
    modulo_numeric, // builtin ::__mod_numeric(runtime, runtime) -- generic numeric modulo, see numeric_literal_mod_pattern
    bitand_numeric, // builtin ::__bit_and_numeric(runtime, runtime) -- generic integral bitwise AND, see numeric_literal_bit_and_pattern
    bitor_numeric, // builtin ::__bit_or_numeric(runtime, runtime) -- generic integral bitwise OR, see numeric_literal_bit_or_pattern
    bitxor_numeric, // builtin ::__bit_xor_numeric(runtime, runtime) -- generic integral bitwise XOR, see numeric_literal_bit_xor_pattern
    shift_left_numeric, // builtin ::__shift_left_numeric(runtime value, runtime count, runtime u32) -- the last one is the builtin_eid of the value's type, see numeric_literal_shift_pattern
    shift_right_numeric, // builtin ::__shift_right_numeric(runtime value, runtime count, runtime u32) -- the same for `>>`
    bitand_bool, // builtin ::__bit_and_bool(runtime bool, runtime bool)->bool -- non-short-circuiting bitwise AND, see bool_bit_and_pattern
    bitor_bool, // builtin ::__bit_or_bool(runtime bool, runtime bool)->bool -- non-short-circuiting bitwise OR, see bool_bit_or_pattern
    bitxor_bool, // builtin ::__bit_xor_bool(runtime bool, runtime bool)->bool -- bitwise XOR, see bool_bit_xor_pattern
    ref_of, // builtin ::__ref_of(runtime integer) -- given a variable's absolute stack index, pushes a NEW blob_reference pointing at it (the variable's own slot is left untouched), see ref_implicit_cast_pattern
    ref_get, // builtin ::__ref_get(runtime ref(T))-> T -- dereferences a ref(T), backs bootstrap.ann's `get`
    ref_set, // builtin ::__ref_set(runtime ref(T), runtime T) -- writes through a ref(T), backs bootstrap.ann's `set`
    ref_rebind, // builtin ::__ref_rebind(runtime ref(of: ref(of: T)), runtime ref(of: T)) -- given an OUTER reference to a ref(T)-typed variable's own slot, overwrites that slot's bytes wholesale with a new ref(T) value (bypassing smart_blob::operator='s write-through special case, unlike ref_set). Like ref_at, never resolved through overload matching -- always emitted directly by rebind_pattern; the signature string is inert
    ref_at, // builtin ::__ref_at(runtime ref(TupleType), runtime integer)-> ref(elementT) -- turns a whole-tuple reference (see ref_of) into a reference to one of its runtime fields, see tuple_get_pattern
    eof_builtin_eid_value
};

#undef ANNIUM_PRINT_BUILTINTYPE_ENUM

class environment : public enable_shared_from_this<environment>
{
    using identifier_builder_t = sonia::lang::identifier_builder<identifier>;
    //using entity_identifier_builder_t = identifier_builder<entity_identifier>;

    using slregistry_t = sonia::lang::string_literal_registry<identifier, small_string>;
    //using qname_registry_t = qname_registry<identifier>;
    using functional_registry_t = sonia::lang::functional_registry<functional>;

    using piregistry_t = sonia::lang::parameterized_identifier_registry<identifier>;
    using eregistry_t = sonia::lang::entity_registry<entity>;
    

    // pools first
    object_pool<semantic::expression_list_t::entry_type> semantic_expression_list_entry_pool_;

    identifier_builder_t identifier_builder_;
    //entity_identifier_builder_t entity_identifier_builder_;
    slregistry_t slregistry_;
    //qname_registry_t qname_registry_;
    functional_registry_t functional_registry_;

    piregistry_t piregistry_;
    eregistry_t eregistry_;

    // semantic
    semantic::managed_expression_list expressions_;

    // vm builtin id -> qname
    std::vector<qname_identifier> vm_builtins_;

    size_t fn_identifier_counter_;

    std::vector<small_string> strings_;

    sonia::lang::compiler_task_tracer task_tracer_;

    invocation::invocable* compile_time_host_ = nullptr;
    vm::run_control run_control_;

public:
    enum class builtin_type
    {
        //integer, 
        decimal
    };

    enum class builtin_fn
    {
        arrayify = 0, unpack, weak_create, weak_lock,
        extern_object_create,
        extern_object_set_property,
        extern_object_get_property,
        tostring, negate,
        eof_builtin_type
    };

    environment();
    ~environment();

    void set_efn(size_t idx, qname_identifier);

    inline void set_efn(builtin_fn bi, qname_identifier fnq)
    {
        set_efn((size_t)bi, std::move(fnq));
    }

    //semantic::invoke_function get_builtin_function(builtin_fn bi) const
    //{
    //    return semantic::invoke_function{ builtins_.at((size_t)bi) };
    //}

    identifier new_identifier();
    identifier make_identifier(string_view);

    qname_identifier new_qname_identifier();
    qname_identifier make_qname_identifier(string_view);
    //qname_identifier get_function_entity_identifier(string_view signature);

    slregistry_t& slregistry() { return slregistry_; }
    //qname_registry_t& qnregistry() { return qname_registry_; }
    //functional_registry_t& fregistry() { return functional_registry_; }

    piregistry_t& piregistry() { return piregistry_; }
    
    ////// functional registry routines
    functional* fregistry_find(qname_view);
    functional& fregistry_resolve(qname_view);
    functional& fregistry_resolve(qname_identifier);

    ////// entity registry routines
    void eregistry_insert(shared_ptr<entity>);
    entity const& eregistry_get(entity_identifier) const;
    template <typename FactoryT>
    inline entity & eregistry_find_or_create(entity const& sample, FactoryT const& factory)
    {
#ifdef SONIA_LANG_DEBUG
        return eregistry_.find_or_create(sample, [this, &factory]() {
            shared_ptr<entity> e = factory();
            std::ostringstream ss;
            e->print_to(ss, *this);
            e->debug_name = ss.str();
            return e;
        });
#else
        return eregistry_.find_or_create(sample, factory);
#endif
    }

    template <typename FtorT>
    inline void eregistry_traverse(FtorT const& ftor) const
    {
        eregistry_.traverse(ftor);
    }

    inline sonia::lang::compiler_task_tracer & task_tracer() noexcept { return task_tracer_; }

    // global constants rotine
    //size_t allocate_constant_index();

    virtual_stack_machine& bvm() { return *bvm_; }

    inline entity_identifier get(builtin_eid bi) const noexcept { return builtin_eids_[(size_t)bi]; }
    inline qname_identifier get(builtin_qnid bi) const noexcept { return builtin_qnids_[(size_t)bi]; }
    inline functional const& fget(builtin_qnid bi) const noexcept { return functional_registry_.resolve(builtin_qnids_[(size_t)bi]); }
    inline identifier get(builtin_id bi) const noexcept { return builtin_ids_[(size_t)bi]; }

    identifier_entity            const& make_identifier_entity(identifier value);
    empty_entity                 const& make_empty_entity(entity_identifier);
    functional_identifier_entity const& make_functional_identifier_entity(qname_identifier value);
    empty_entity                 const& make_empty_entity(entity const&);
    qname_entity                 const& make_qname_entity(qname_view value);
    
    generic_literal_entity       const& make_nil_entity(entity_identifier type);
    generic_literal_entity       const& make_bool_entity(bool value, entity_identifier type = {});
    generic_literal_entity       const& make_integer_entity(numetron::integer_view value, entity_identifier type = {});
    generic_literal_entity       const& make_decimal_entity(numetron::decimal_view value, entity_identifier type = {});
    generic_literal_entity       const& make_string_entity(string_view value, entity_identifier type = {});
    generic_literal_entity       const& make_generic_entity(smart_blob value, entity_identifier type);
    basic_signatured_entity      const& make_basic_signatured_entity(entity_signature&&);
    basic_signatured_entity      const& make_array_type_entity(entity_identifier element_type, optional<size_t> size = nullopt);
    basic_signatured_entity      const& make_array_entity(entity_identifier element_type, span<entity_identifier> const& values);
    entity                       const& make_union_type_entity(span<entity_identifier> const& types);

    //void push_entity(shared_ptr<entity>);

    //variable_entity& new_variable(qname_view, resource_location const&, entity_identifier type, variable_entity::kind);

    //void put_function(shared_ptr<function_t> f)
    //{
    //    functions_.emplace_back(std::move(f));
    //}

    ////////////////////// builtins
    //qname const& builtin(builtin_type bit) const
    //{
    //    return builtins_[(int)bit];
    //}


    ///
    void append_path(fs::path p)
    {
        additional_paths_.emplace_back(std::move(p));
    }

    ast_resource const& get_resource(resource_identifier const&) const;
    ast_resource const& get_resource(string_view code);
    ast_resource const& get_resource(fs::path const& rpath, resource_identifier const& context);
    ast_resource const& get_resource(fs::path const& rpath, fs::path const* context);
    
    functional& resolve_functional(qname_view);

    std::ostream& print_to(std::ostream&, identifier const&) const;
    std::ostream& print_to(std::ostream&, entity_identifier const&) const;
    std::ostream& print_to(std::ostream&, entity const&) const;
    std::ostream& print_to(std::ostream&, entity_signature const&) const;
    std::ostream& print_to(std::ostream&, qname_view const&) const;
    inline std::ostream& print_to(std::ostream& os, qname const& q) const { return print_to(os, (qname_view)q); }
    std::ostream& print_to(std::ostream&, qname_identifier const&) const;
    std::ostream& print_to(std::ostream&, field_descriptor const&) const;
    std::ostream& print_to(std::ostream&, small_u32string const&, bool in_quotes = false) const;
    std::ostream& print_to(std::ostream&, resource_location const&, string_view indent = {}, resource_print_mode_t = resource_print_mode_t::default_mode) const;
    std::ostream& print_to(std::ostream&, syntax_expression const*) const;
    inline std::ostream& print_to(std::ostream& os, syntax_expression const& expr) const { return print_to(os, &expr); }
    std::ostream& print_to(std::ostream&, syntax_pattern::signature_descriptor const&) const;
    std::ostream& print_to(std::ostream&, syntax_pattern const&) const;
    std::ostream& print_to(std::ostream&, semantic::expression const&) const;
    std::ostream& print_to(std::ostream&, semantic::expression_list_t const&) const;
    std::ostream& print_to(std::ostream&, error const&) const;

    template <typename T, typename ... AdditionalArgsT>
    std::string print(T const& value, AdditionalArgsT && ... args) const
    {
        std::ostringstream ss;
        print_to(ss, value, std::forward<AdditionalArgsT>(args) ...);
        return ss.str();
    }

    template <typename T, typename ... AdditionalArgsT>
    small_string as_string(T const& value, AdditionalArgsT && ... args) const
    {
        std::ostringstream ss;
        print_to(ss, value, std::forward<AdditionalArgsT>(args) ...);
        return small_string{ ss.str() };
    }

    std::string describe_efn(size_t index) const;

    void set_cout_writer(function<void(string_view)> writer)
    {
        cout_writer_ = std::move(writer);
    }

    void write_cout(string_view str)
    {
        if (cout_writer_) cout_writer_(str);
        else {
            GLOBAL_LOG_INFO() << str;
        }
    }

    // semantic
    void push_back_expression(semantic::expression_list_t&, semantic::expression&&);
    void push_back_expression(semantic::expression_list_t&, semantic::expression_span&, semantic::expression&&);
    void release(semantic::expression_list_t::entry_type&&);
    void store(semantic::managed_expression_list&&);

    inline variable_identifier new_variable_identifier() noexcept
    {
        return variable_identifier{ variable_identifier_gencount_.fetch_add(1) };
    }

    //// compiler
    intptr_t retrieve_function_rt_identifier(internal_function_entity const&);

    size_t compile(internal_function_entity const&);

    // The host used to run compiler-owned bytecode *during compilation* (consteval, see
    // CONSTEVAL_CTFE_PLAN.md section 3.5) -- deliberately the same chained_host the compiled
    // program itself will run with, parents included; set once by annium_impl right after both
    // it and environment exist. Not the same thing as a vm::context's own `penv`, which is
    // supplied fresh per run; this is just where the compiler finds the host to hand it, since
    // environment otherwise has no notion of a host at all.
    inline void set_compile_time_host(invocation::invocable* host) noexcept { compile_time_host_ = host; }
    inline invocation::invocable* compile_time_host() const noexcept { return compile_time_host_; }

    // the limits and the cancel of the instance's runs, those of `consteval` included
    inline vm::run_control& runs() noexcept { return run_control_; }

    //// utility
    std::unique_ptr<arena> acquire_arena();
    void release_arena(std::unique_ptr<arena>);

protected:
    void setup_type(builtin_qnid, builtin_eid);

    template <typename OutputIteratorT, typename UndefinedFT>
    OutputIteratorT identifier_printer(identifier const&, string_view prefix, OutputIteratorT, UndefinedFT const&) const;

    template <typename OutputIteratorT, typename UndefinedFT>
    OutputIteratorT name_printer(qname_view const&, OutputIteratorT, UndefinedFT const&) const;

    std::pair<functional*, fn_pure> parse_extern_fn(string_view signature, arena &);

    //template <std::derived_from<builtin_fn_pattern> PT>
    //void set_extern(string_view sign, void(*pfn)(vm::context&));

    //template <std::derived_from<functional::pattern> PT>
    //void set_const_extern(string_view sig);

    template <std::derived_from<builtin_fn_pattern> PT = builtin_fn_pattern>
    entity_identifier set_builtin_extern(string_view name, void(*pfn)(vm::context&));

private:
    struct resource_hash
    {
        using is_transparent = void;
        inline size_t operator() (shared_ptr<ast_resource> const& res) const noexcept { return res->hash(); }
        inline size_t operator() (string_view const& sv) const noexcept { return std::hash<string_view>{}(sv); }
        inline size_t operator() (fs::path const& p) const noexcept { return std::hash<fs::path>{}(p); }
    };

    struct resource_equal
    {
        using is_transparent = void;
        inline bool operator() (shared_ptr<ast_resource> const& l, shared_ptr<ast_resource> const& r) const noexcept
        {
            return l->equal(*r);
        }

        bool operator() (string_view const& l, shared_ptr<ast_resource> const& r) const noexcept;
        inline bool operator() (shared_ptr<ast_resource> const& l, string_view const& r) const noexcept { return operator()(r, l); }
        bool operator() (fs::path const& l, shared_ptr<ast_resource> const& r) const noexcept;
        inline bool operator() (shared_ptr<ast_resource> const& l, fs::path const& r) const noexcept { return operator()(r, l); }
    };

    mutable fibers::mutex resources_mutex_;
    mutable fibers::mutex arenas_mutex_;
    std::unordered_set<shared_ptr<ast_resource>, resource_hash, resource_equal> resources_;
    small_vector<shared_ptr<ast_resource>, 4> flat_resources_;
    small_vector<std::unique_ptr<arena>, 1> arenas_;
    std::atomic<size_t> variable_identifier_gencount_ = 1;

    std::array<identifier, (size_t)builtin_id::eof_builtin_id_value> builtin_ids_;
    std::array<qname_identifier, (size_t)builtin_qnid::eof_builtin_qnids_value> builtin_qnids_;
    std::array<entity_identifier, (size_t)builtin_eid::eof_builtin_eid_value> builtin_eids_;

    std::unique_ptr<virtual_stack_machine> bvm_;
    std::unique_ptr<vmasm::generic_asm_builder> asm_builder_;
    std::vector<fs::path> additional_paths_;

    function<void(string_view)> cout_writer_;
};

}
