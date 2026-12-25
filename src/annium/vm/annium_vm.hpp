//  Sonia.one framework(c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <unordered_map>
#include <ranges>
#include <chrono>
#include <vector>

#include "sonia/variant.hpp"
#include "sonia/shared_ptr.hpp"
#include "sonia/span.hpp"

#include "sonia/utility/invocation/invocation.hpp"
#include "sonia/utility/lang/vm.hpp"

#include "annium/terms.hpp"
#include "annium/environment.hpp"
#include "annium/vm/asm_builder.hpp"
#include "annium/vm/run_chain.hpp"

#ifdef SONIA_LANG_DEBUG
#   define SONIA_VM_FN_IDENTITY_STORE_SIZE (2 * sizeof(void*) + sizeof(std::string_view))
#else
#   define SONIA_VM_FN_IDENTITY_STORE_SIZE (2 * sizeof(void*))
#endif

namespace annium::vm {

static_assert(sizeof(annium::vmasm::fn_identity<identifier>) <= SONIA_VM_FN_IDENTITY_STORE_SIZE);
static_assert(sizeof(annium::vmasm::fn_identity<qname_identifier>) <= SONIA_VM_FN_IDENTITY_STORE_SIZE);

/*
class variable
{
    using variant_t = variant<smart_blob, shared_ptr<smart_blob>>;

public:
    variable() = default;
    variable(smart_blob sb) : value_{std::move(sb) } {}

    variable& operator= (smart_blob rhs)
    {
        if (smart_blob* psb = sonia::get<smart_blob>(&value_); psb) {
            *psb = std::move(rhs);
        } else {
            *sonia::get<shared_ptr<smart_blob>>(value_) = std::move(rhs);
        }
        return *this;
    }

    variable(variable const& rhs) = default;
    variable(variable && rhs) = default;
    variable& operator=(variable const& rhs) = default;
    variable& operator=(variable&& rhs) = default;

    //// copy/move construction and assisgnment don't copy 'referenceness' of a variable, just a value
    //variable(variable const& rhs) : value_{ smart_blob{rhs.get()} } {}
    //variable(variable&& rhs) : value_{ smart_blob{std::move(rhs.get())} } {}
    //variable& operator=(variable const& rhs) { return operator=(smart_blob{rhs.get()}); }
    //variable& operator=(variable&& rhs) { return operator=(smart_blob{ std::move(rhs.get()) }); }

    void referify()
    {
        if (smart_blob * psb = sonia::get<smart_blob>(&value_); psb) {
            auto p = make_shared<smart_blob>(std::move(*psb));
            value_ = std::move(p);
        }
    }

    smart_blob & get()
    {
        if (smart_blob* psb = sonia::get<smart_blob>(&value_); psb) return *psb;
        return *sonia::get<shared_ptr<smart_blob>>(value_);
    }

    blob_result const& get() const
    {
        if (smart_blob const* psb = sonia::get<smart_blob>(&value_); psb) return **psb;
        return **sonia::get<shared_ptr<smart_blob>>(value_);
    }

    bool is_nil() const { return get().type == blob_type::nil; }
    bool is_reference() const { return !!value_.which(); }
    
    blob_result const& operator*() const { return get(); }

    template <typename T>
    decltype(auto) as() const { return ::as<T>(get()); }

private:
    variant_t value_;
};


template <typename Elem, typename Traits>
inline std::basic_ostream<Elem, Traits>& operator<<(std::basic_ostream<Elem, Traits>& os, variable const& v)
{
    if (v.is_reference()) {
        return os << '&' << *v;
    }
    return os << *v;
}
*/

// Optional statistics of the extern function calls of a run, by efn index: the number of calls and the time
// spent in them (inclusive: a call back into the VM from the host counts in the calling function).
struct efn_profile
{
    struct entry
    {
        size_t calls = 0;
        std::chrono::steady_clock::duration time{};
    };
    std::vector<entry> entries;
};

class context : public sonia::vm::basic_context<smart_blob>
{
    using call_stack_type = std::vector<uint32_t>;
    call_stack_type call_stack_;

    using stack_frames_type = std::vector<uint32_t>;
    stack_frames_type stack_frames_;

public:
    bool is_zero(variable_type const&) const noexcept;
    bool is_positive(variable_type const&) const noexcept;
    bool is_negative(variable_type const&) const noexcept;
    void cmp();

    variable_type value_of(size_t val) const { return ui64_blob_result(val); }

    string_view describe_address(size_t /*address*/) const;

    size_t callp(size_t ret_address);
    std::string callp_describe() const;

    void efn(size_t fn_index);
    std::string ecall_describe(size_t) const;

    using vm_t = sonia::vm::virtual_stack_machine<context>;

    // `chain`: of the chain_scope the caller has opened
    context(environment& e, run_chain& chain, invocation::invocable* penv = nullptr);
    
    context(context const&) = delete;
    context& operator=(context const&) = delete;

    inline environment& get_environment() const noexcept { return environment_; }

    // Runs the code at the address till its `ret`, counted by the chain. The only way to run code: a direct
    // vm_t::run() would not check the nesting of the runs.
    void run(size_t address);

    // the hook of sonia::vm::runner: control is about to go back
    inline void on_backward_jump() { chain_.step(); }

    // builtins
    void is_nil();
    //void arrayify();
    void unpack();
    void referify();
    void weak_create();
    void weak_lock();
    void extern_variable_get();
    void extern_variable_set();
    //void construct_extern_object();
    //void extern_object_create();
    //void extern_object_set_property();
    void extern_object_get_property();
    //void construct_function();

    //void call_function_object();

    static small_string camel2kebab(string_view cc);

    inline size_t consts_size() const noexcept { return vm_.consts().size(); }
    

    variable_type const& const_at(size_t i) const
    {
        size_t ssz = consts_size();
        if (ssz <= i) [[unlikely]] {
            THROW_INTERNAL_ERROR("wrong static var index");
        }
        return vm_.consts()[i];
    }

    variable_type const& stack_at(size_t i) const
    {
        size_t ssz = stack_size();
        if (ssz <= i) [[unlikely]] {
            THROW_INTERNAL_ERROR("wrong stack index");
        }
        return stack()[i];
    }

    variable_type & stack_at(size_t i)
    {
        size_t ssz = stack_size();
        if (ssz <= i) [[unlikely]] {
            THROW_INTERNAL_ERROR("wrong stack index");
        }
        return stack()[i];
    }

    // a subrange rather than a span: the stack is a std::deque (see vm2.hpp's stack_type), whose
    // storage isn't contiguous, but every caller just iterates the result, so a non-owning view
    // over deque's own (random-access, just not contiguous) iterators is enough - no copy needed.
    std::ranges::subrange<stack_type::const_iterator> stack_subrange(size_t last_offset, size_t count) const
    {
        size_t ssz = stack_size();
        if (ssz < last_offset + count) [[unlikely]] {
            THROW_INTERNAL_ERROR("wrong stack index");
        }
        auto begin = stack().begin() + (ssz - last_offset - count);
        return { begin, begin + count };
    }

    void stack_collapse(size_t n = 1)
    {
        size_t ssz = stack_size();
        if (ssz <= n) [[unlikely]] {
            THROW_INTERNAL_ERROR("wrong collapse count");
        }
        stack().at(ssz - n - 1).swap(stack_back());
        stack().resize(ssz - n);
    }

    template <typename T>
    requires (std::is_convertible_v<std::remove_cvref_t<T>, variable_type>)
    void stack_push(T && b)
    {
        stack().emplace_back(std::forward<T>(b));
    }

    void call_stack_push(size_t address)
    {
        chain_.enter_call();
        call_stack_.push_back(static_cast<uint32_t>(address));
    }

    optional<size_t> call_stack_pop()
    {
        if (call_stack_.empty()) return nullopt;
        size_t address = call_stack_.back();
        call_stack_.pop_back();
        chain_.leave_call();
        return address;
    }

    optional<size_t> call_stack_back() const
    {
        return call_stack_.empty() ? optional<size_t>{} : call_stack_.back();
    }

    void frame_stack_push()
    {
        stack_frames_.emplace_back(static_cast<uint32_t>(stack_size()));
    }

    void frame_stack_pop()
    {
        if (!stack_frames_.empty()) stack_frames_.pop_back();
    }

    size_t frame_stack_back() const
    {
        return stack_frames_.empty() ? 0 : stack_frames_.back();
    }

    small_string generate_object_id() const;

    inline void set_efn_profile(efn_profile* p) noexcept { efn_profile_ = p; }

    inline invocation::invocable* scope() const noexcept { return penv_; }
    inline invocation::invocable& env() const
    {
        if (!penv_) {
            throw exception("The environment object is not defined.");
        }
        return *penv_;
    }

private:
    mutable size_t id_counter_{ 0 };
    environment& environment_;
    vm_t& vm_;
    run_chain& chain_;
    invocation::invocable* penv_;
    efn_profile* efn_profile_ = nullptr;
};

} // namespace annium::vm

namespace annium {

class virtual_stack_machine : public sonia::vm::virtual_stack_machine<vm::context>
{
    using base_t = sonia::vm::virtual_stack_machine<vm::context>;

public:
    virtual_stack_machine();

    enum class builtin_fn
    {
        is_nil = 0,
        /*arrayify,*/ unpack,
        referify, weak_create, weak_lock,
        //function_constructor,
        /*extern_object_create, extern_object_set_property,*/ extern_object_get_property,
        extern_variable_get, extern_variable_set,
        eof_type
    };

    using base_t::append_ecall;
    void append_ecall(builtin_fn fn);

};

}
