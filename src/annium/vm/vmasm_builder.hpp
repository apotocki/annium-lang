//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <unordered_map>
#include <unordered_set>
#include <variant>

#include <boost/intrusive/list.hpp>

#include <boost/multi_index_container.hpp>
#include <boost/multi_index/hashed_index.hpp>

#include "sonia/small_vector.hpp"
#include "sonia/utility/object_pool.hpp"

#include "sonia/utility/lang/vm.hpp"

#include "asm_builder.hpp"
#include "annium/vm/annium_vm.hpp"

#define VM_INSTRUCTION_ENTRIED_POOL_SIZE 128

namespace annium::vmasm {

template <typename ContextT>
class builder : public generic_asm_builder
{
    using variable_type = typename ContextT::variable_type;

public:
    using vm_t = sonia::vm::virtual_stack_machine<ContextT>;
    using op_t = typename vm_t::op;

    using function_identity_store_t = automatic_polymorphic<function_identity, SONIA_VM_FN_IDENTITY_STORE_SIZE>;

    struct instruction_entry;
    struct label
    {
        instruction_entry* ie;
        inline bool operator==(label const& rhs) const noexcept { return ie == rhs.ie; }
    };

    using operand_t = std::variant<null_t, size_t, label const*, function_identity_store_t>;
    struct instruction_entry
    {
        boost::intrusive::list_member_hook<> hook;
        operand_t operand;
        vm_t::op operation;
    };

    using instruction_list_type = boost::intrusive::list<
        instruction_entry,
        boost::intrusive::member_hook<instruction_entry, boost::intrusive::list_member_hook<>, &instruction_entry::hook>>;

    struct function_descriptor
    {
        function_identity_store_t id;
        optional<size_t> address;
        optional<size_t> index; // index of a const used to store real fn address
        instruction_list_type instructions;

        inline explicit function_descriptor(function_identity const& idval) noexcept : id{ idval } {}

        inline friend bool operator==(function_descriptor const& l, function_descriptor const& r) noexcept { return *l.id == *r.id; }
        inline friend size_t hash_value(function_descriptor const& v) noexcept { return v.id->hash(); }

        void free(builder & b)
        {
            while (!instructions.empty()) {
                auto& i = instructions.back();
                instructions.pop_back();
                b.free_entry(i);
            }
        }
    };

    struct fd_equal
    {
        using is_transparent = void;
        inline bool operator()(function_descriptor const& l, function_identity const& r) const noexcept { return *l.id == r; }
        inline bool operator()(function_identity const& l, function_descriptor const& r) const noexcept { return l == *r.id; }
        inline bool operator()(function_descriptor const& l, function_descriptor const& r) const noexcept { return *l.id == *r.id; }
    };

    class function_builder
    {
        builder& builder_;
        function_descriptor& dr_;

        using label_set_t = boost::multi_index::multi_index_container<
            label,
            boost::multi_index::indexed_by<
                boost::multi_index::hashed_non_unique<
                    boost::multi_index::member<label, instruction_entry *, &label::ie>
                >
            >
        >;

        label_set_t labels_;

        struct block
        {
            op_t operation;
            uint8_t op_supposed_size : 3;
            uint8_t op_applied_size : 3;
            uint8_t deps_calculated : 1;
            uint8_t need_recalculation : 1;
            instruction_entry const* operand;

            small_vector<uint8_t, 16> code;
            small_vector<uint_least32_t, 4> dependent_block_indices;

            inline explicit block() noexcept
                : operation{ op_t::noop }, op_supposed_size{ 0 }, op_applied_size{ 0 }, deps_calculated{ 0 }, need_recalculation{ 1 }, operand{ nullptr }
            { }

            inline void append(op_t op) { code.push_back(static_cast<uint8_t>(op)); }
            inline void append(op_t op, size_t param) { append(op); append_uint(param); }
            void append_uint(size_t);
        };
        
    public:
        inline explicit function_builder(builder& b, function_descriptor& fd) noexcept
            : builder_{ b }, dr_{ fd }
        {
            labels_.insert(label{ nullptr });
        }

        function_builder(function_builder const&) = delete;
        function_builder& operator=(function_builder const&) = delete;

        inline instruction_entry* current_entry()
        {
            return dr_.instructions.empty() ? nullptr : &dr_.instructions.back();
        }

        inline label const* make_label()
        {
            instruction_entry* ie = current_entry();
            label const& lbl = *labels_.insert(label{ ie }).first;
            return &lbl;
        }

        void append_push_pooled_const(variable_type&&);

        void append_op(op_t op, operand_t arg = {});

        inline void append_noop() { append_op(op_t::noop); }

        inline void append_push(size_t num) { append_op(op_t::push, num); }
        inline void append_pushc(size_t num) { append_op(op_t::pushc, num); }
        inline void append_dup() { append_op(op_t::dup); }
        inline void append_push_stsz() { append_op(op_t::push_stsz); }
        //inline void append_push_stsz(size_t num) { append_op(op_t::push_stsz, num); }
        inline void append_pushr(size_t offset) { append_op(op_t::pushr, offset); }
        inline void append_pushi(size_t num) { append_op(op_t::pushi, num); }
        inline void append_pushfp() { append_op(op_t::pushfp); }
        inline void append_fpush(intptr_t fpos) { fpos >= 0 ? append_op(op_t::fppush, static_cast<size_t>(fpos)) : append_op(op_t::fnpush, static_cast<size_t>(-fpos)); }
        inline void append_fpushi(intptr_t fpos) { fpos >= 0 ? append_op(op_t::fppushi, static_cast<size_t>(fpos)) : append_op(op_t::fnpushi, static_cast<size_t>(-fpos)); }
        
        inline void append_pop(size_t num = 1) { append_op(op_t::popn, num); }
        inline void append_popfp() { append_op(op_t::popfp); }
        inline void append_truncatefp(intptr_t offset) { offset >= 0 ? append_op(op_t::truncatefpp, static_cast<size_t>(offset)) : append_op(op_t::truncatefpn, static_cast<size_t>(-offset)); }

        inline void append_set(size_t num) { append_op(op_t::set, num); }
        inline void append_setr(size_t offset) { append_op(op_t::setr, offset); }
        inline void append_fset(intptr_t fpos) { fpos >= 0 ? append_op(op_t::fpset, static_cast<size_t>(fpos)) : append_op(op_t::fnset, static_cast<size_t>(-fpos)); }
        
        inline void append_indexc() { append_op(op_t::indexc); }
        inline void append_indexs(intptr_t shift) { shift >= 0 ? append_op(op_t::pindexs, static_cast<size_t>(shift)) : append_op(op_t::nindexs, static_cast<size_t>(-shift)); }

        inline void append_call(function_identity const& fnident) { append_op(op_t::call, fnident); }
        //inline void append_call(size_t address) { append_op(op_t::call, address); }
        inline void append_ecall(size_t fnindex) { append_op(op_t::ecall, fnindex); }
        inline void append_callp() { append_op(op_t::callp); }
        inline void append_ret() { append_op(op_t::ret); }

        void append_collapse(size_t num) { append_op(op_t::collapse, num); }

        inline void append_jmp(operand_t ebefore) { append_op(op_t::jmp, std::move(ebefore)); }

        void remove(instruction_entry* e)
        {
            auto it = dr_.instructions.s_iterator_to(*e);
            instruction_entry* prev_e = nullptr;
            if (it != dr_.instructions.begin()) {
                auto pit = it; --pit;
                prev_e = &*pit;
            }
            for (;;) {
                auto lit = labels_.find(e);
                if (lit == labels_.end()) break;
                labels_.modify(lit, [prev_e](label& l) { l.ie = prev_e; });
            }
            dr_.instructions.erase(it);
            builder_.free_entry(*e);
        }

        void materialize();
    };

public:
    explicit builder(vm_t& vm)
        : vm_{ vm }
        , entries_{VM_INSTRUCTION_ENTRIED_POOL_SIZE} {}

    ~builder();

    function_descriptor& resolve_function(function_identity const&);
    function_builder create_function(function_identity const&);
    size_t add_pooled_const(variable_type&&);

    inline instruction_entry& new_entry() { return *entries_.new_object(); }
    inline void free_entry(instruction_entry& e) noexcept { entries_.delete_object(&e); }

    inline size_t allocate_constant_index() { return vm_.push_const(smart_blob{}); }

    inline vm_t& get_vm() noexcept { return vm_; }

private:
    vm_t & vm_;

    std::unordered_set<function_descriptor, hasher, fd_equal> fns_;

    object_pool<instruction_entry, spin_mutex> entries_;

    std::unordered_map<blob_result, size_t, hasher, blob_result_strict_equal_to> literals_;
};

template <typename ContextT>
builder<ContextT>::~builder()
{
    for (auto& fn : fns_) {
        const_cast<function_descriptor&>(fn).free(*this);
    }
    fns_.clear();
}

template <typename ContextT>
typename builder<ContextT>::function_descriptor& builder<ContextT>::resolve_function(function_identity const& id)
{
    auto it = fns_.find(id);
    if (it == fns_.end()) it = fns_.emplace_hint(it, id);
    return const_cast<function_descriptor&>(*it);
}

template <typename ContextT>
typename builder<ContextT>::function_builder builder<ContextT>::create_function(function_identity const& id)
{
    auto it = fns_.find(id);
    if (it != fns_.end()) {
        throw exception("function with the specified identity already exists");
    }
    it = fns_.emplace_hint(it, id);
    return function_builder{*this, const_cast<function_descriptor&>(*it)};
}

template <typename ContextT>
size_t builder<ContextT>::add_pooled_const(variable_type&& value)
{
    auto it = literals_.find(*value);
    if (it == literals_.end()) {
        size_t index = vm_.push_const(std::move(value));
        it = literals_.emplace_hint(it, *vm_.consts()[index], index);
        //GLOBAL_LOG_DEBUG() << "new const value: " << vm_.consts()[index] << " -> C["sv << index << "]"sv;
    } else {
        //GLOBAL_LOG_DEBUG() << "found value: " << value << " at C[" << it->second << "]"sv;
    }
    return it->second;
}

template <typename ContextT>
void builder<ContextT>::function_builder::append_op(op_t op, operand_t arg)
{
    instruction_entry& e = builder_.new_entry();
    e.operation = op;
    e.operand = std::move(arg);
    dr_.instructions.push_back(e);
}

template <typename ContextT>
void builder<ContextT>::function_builder::append_push_pooled_const(variable_type&& value)
{
    size_t pos = builder_.add_pooled_const(std::move(value));
    append_pushc(pos);
}

template <typename ContextT>
void builder<ContextT>::function_builder::block::append_uint(size_t uval)
{
    uint8_t b = static_cast<uint8_t>(uval & 0x7f);
    bool has_more = !!(uval - b);
    code.push_back(b);
    if (!has_more) return;
    size_t pos = code.size() - 1;
    for (;;) {
        uval >>= 7;
        uint8_t b = static_cast<uint8_t>(uval & 0x7f);
        bool has_more = !!(uval - b);
        code.push_back(b + 0x80);
        if (!has_more) {
            std::reverse(code.begin() + pos, code.end());
            return;
        }
    }
}

template <typename ContextT>
void builder<ContextT>::function_builder::materialize()
{
    dr_.address = builder_.vm_.get_ip(); // needs here to enable recursive calls

    // build blocks
    std::vector<block> blocks;
    blocks.emplace_back();

    std::unordered_map<instruction_entry const*, size_t> label_block_indices;
    label_block_indices[nullptr] = 0; // a label before the first instruction

    for (instruction_entry& e : dr_.instructions) {
        switch (e.operation) {
        case op_t::noop:
        case op_t::cmp:
        case op_t::push_stsz:
        case op_t::pushfp:
        case op_t::dup:
        case op_t::indexc:
        case op_t::popfp:
        case op_t::pop:
        case op_t::ret:
        case op_t::callp:
            blocks.back().append(e.operation);
            break;
        case op_t::push:
        case op_t::pushc:
        case op_t::pushr:
        case op_t::pushi:
        case op_t::fppush:
        case op_t::fnpush:
        case op_t::fppushi:
        case op_t::fnpushi:
        case op_t::set:
        case op_t::setr:
        case op_t::fpset:
        case op_t::fnset:
        case op_t::pindexs:
        case op_t::nindexs:
        case op_t::truncatefpp:
        case op_t::truncatefpn:
            blocks.back().append(e.operation, get<size_t>(e.operand));
            break;
        case op_t::popn:
            {
                size_t num = get<size_t>(e.operand);
                if (num == 1) {
                    blocks.back().append(op_t::pop);
                } else if (num) {
                    blocks.back().append(e.operation, num);
                }
                break;
            }
        case op_t::ecall:
            {
                size_t fnindex = get<size_t>(e.operand);
                if (fnindex < 128) blocks.back().append(static_cast<op_t>(128 + fnindex));
                else blocks.back().append(e.operation, fnindex);
                break;
            }
        case op_t::collapse:
        {
            size_t num = get<size_t>(e.operand);
            if (!num) continue;
            blocks.back().append(e.operation, num);
            break;
        }
        case op_t::call:
        {
            function_identity const& fnident = get<function_identity_store_t>(e.operand);
            function_descriptor& fd = builder_.resolve_function(fnident);
            if (fd.address) {
                blocks.back().append(e.operation, *fd.address);
            } else {
                if (!fd.index) {
                    fd.index = builder_.allocate_constant_index();
                }
                blocks.back().append(op_t::pushc, *fd.index);
                blocks.back().append(op_t::callp);
            }
            break;
        }
        case op_t::jne:
        case op_t::je:
        case op_t::jg:
        case op_t::jge:
        case op_t::jl:
        case op_t::jle:
        case op_t::jmp:
        {
            block& cur_block = blocks.back();
            cur_block.operation = e.operation;
            cur_block.operand = get<label const*>(e.operand)->ie;
            cur_block.op_supposed_size = 2;
            blocks.emplace_back();
            break;
        }

        default:
            THROW_NOT_IMPLEMENTED_ERROR("function_builder::materialize");
        }
        
        if (labels_.contains(&e)) {
            if (!blocks.back().code.empty()) {
                label_block_indices[&e] = blocks.size();
                blocks.emplace_back();
            } else { // new block has been already appended
                label_block_indices[&e] = blocks.size() - 1;
            }
        }
    }

    if (blocks.size() == 1) {
        builder_.vm_.append(blocks.front().code);
        dr_.free(builder_);
        return;
    }

    small_vector<int_least32_t, 16> block_offsets;
    block_offsets.resize(blocks.size(), 0);

    int_least32_t accum_offset = 0;
    size_t block_index = 0;
    for (block& b : blocks) {
        block_offsets[block_index++] = accum_offset;
        accum_offset += static_cast<int_least32_t>(b.code.size()) + b.op_supposed_size;
    }

    for (block_index = 0; block_index < blocks.size();) {
        block& b = blocks[block_index];
        if (b.operation != op_t::noop && b.need_recalculation) { // not by the operand: it is null for a jump to the start
            b.need_recalculation = 0;
            auto it = label_block_indices.find(b.operand);
            BOOST_ASSERT(it != label_block_indices.end());
            b.code.resize(b.code.size() - b.op_applied_size);
            b.op_applied_size = 0;
            size_t csz = b.code.size();
            //BOOST_ASSERT(it->second.second != -1); // block must be defined
            size_t jmp_block_index = it->second;
            if (!b.deps_calculated) {
                for (block & db : (jmp_block_index > block_index ? span{ blocks }.subspan(block_index + 1, jmp_block_index - block_index - 1) : span{ blocks }.subspan(jmp_block_index, block_index - jmp_block_index))) {
                    db.dependent_block_indices.push_back(static_cast<uint_least32_t>(block_index));
                }
                b.deps_calculated = 1;
            }
            
            switch (b.operation) {
            case op_t::noop:
                break;
            case op_t::jmp:
            case op_t::jg:
            case op_t::jge:
            case op_t::jl:
            case op_t::jle:
            case op_t::je:
            case op_t::jne:
                {
                    int_least32_t jmp_offset = static_cast<int_least32_t>(block_offsets[jmp_block_index]) - static_cast<int_least32_t>(block_offsets[block_index] + csz);
                    if (jmp_offset > 0) {
                        // positive offset command modification
                        b.append((op_t)(((uint8_t)b.operation) + 1), static_cast<size_t>(jmp_offset));
                    } else {
                        // negative offset command modification
                        b.append((op_t)(((uint8_t)b.operation) + 2), static_cast<size_t>(-jmp_offset));
                    }
                    b.op_applied_size = static_cast<uint8_t>(b.code.size() - csz);
                    break;
                }
            default:
                THROW_INTERNAL_ERROR("unexpected final block operation");
            }
            if (b.op_applied_size != b.op_supposed_size) {
                // update offsets
                int_least32_t delta = static_cast<int_least32_t>(b.op_applied_size) - static_cast<int_least32_t>(b.op_supposed_size);
                for (size_t i = block_index + 1; i < blocks.size(); ++i) {
                    block_offsets[i] += delta;
                }
                b.op_supposed_size = b.op_applied_size;

                // invalidate dependent blocks
                if (!b.dependent_block_indices.empty()) {
                    for (int dbidx : b.dependent_block_indices) {
                        blocks[dbidx].need_recalculation = 1;
                    }
                    
                    // if jmp_block_index > block_index, we need also to invalidate current block too
                    if (jmp_block_index > block_index) {
                        b.need_recalculation = 1;
                        block_index = (std::min)(block_index, (size_t)b.dependent_block_indices.front());
                    } else {
                        BOOST_ASSERT(block_index > b.dependent_block_indices.front());
                        block_index = b.dependent_block_indices.front();
                    }
                    continue;
                } else if (delta > 0) {
                    // block offsets after current block have been changed, but there are no dependent blocks to invalidate
                    // so we need to recalculate current block to update its jump offset
                    b.need_recalculation = 1;
                    continue;
                }
            }
        }
        ++block_index;
    }

    for (block& b : blocks) {
        builder_.vm_.append(b.code);
    }
    dr_.free(builder_);
}

}
