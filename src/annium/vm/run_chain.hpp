//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <atomic>
#include <limits>
#include <mutex>

#include "sonia/string.hpp"
#include "sonia/utility/invocation/invocation.hpp"

#include "annium/run_limits.hpp"

namespace annium::vm {

using namespace sonia;

class run_chain;
struct fiber_runs;

// What the runs of a language instance share: the limits, the cancel, the list of the chains that are running now
// (several, if the host runs scripts in several threads or fibers).
class run_control
{
    friend class chain_scope;

    std::mutex mtx_;
    run_limits limits_;
    bool cancel_ = false; // stays raised until a chain it stopped has ended, or until clear_cancel()
    run_chain* chains_ = nullptr;

public:
    run_control() = default;
    run_control(run_control const&) = delete;
    run_control& operator=(run_control const&) = delete;

    void set_limits(run_limits const&); // for the chains that start later
    void cancel() noexcept;
    void clear_cancel() noexcept;

private:
    void attach(run_chain&);
    void detach(run_chain&) noexcept;
};

// The state of a chain: an outermost run and the runs nested in it. It lives in the chain_scope of the outermost run;
// only its own fiber uses it, apart from the cancel flag.
class run_chain
{
    friend class run_control;
    friend class chain_scope;

    uint64_t steps_left_ = 0;
    std::atomic<bool> cancel_{ false };
    uint32_t call_depth_ = 0;
    uint32_t call_depth_limit_ = 0;
    uint32_t runs_ = 0; // being executed now
    uint32_t nested_runs_limit_ = 0;
    run_status stop_reason_ = run_status::ok; // out_of_steps or cancelled: every run of the chain stops at its next step
    bool too_deep_ = false; // a depth limit has been hit, and no run has succeeded since then
    run_limits limits_;

    run_control& control_;
    run_chain* outer_ = nullptr; // the chain of another instance this one runs in (the same fiber)
    run_chain* prev_ = nullptr;  // the list of run_control
    run_chain* next_ = nullptr;

public:
    explicit run_chain(run_control& control) noexcept : control_{ control } {}
    run_chain(run_chain const&) = delete;
    run_chain& operator=(run_chain const&) = delete;

    inline void step()
    {
        if (!steps_left_ || cancel_.load(std::memory_order_relaxed)) [[unlikely]] stop();
        --steps_left_;
    }

    inline void enter_call()
    {
        step();
        if (call_depth_ >= call_depth_limit_) [[unlikely]] call_too_deep();
        ++call_depth_;
    }

    inline void leave_call() noexcept { --call_depth_; }

    // throws if the chain has been stopped, or if a cancel is raised
    inline void check()
    {
        if (stop_reason_ != run_status::ok || cancel_.load(std::memory_order_relaxed)) stop();
    }

    // an execution of the VM within the chain
    class run_guard
    {
        run_chain& chain_;
        uint32_t call_depth_;

    public:
        explicit run_guard(run_chain&);
        ~run_guard();
        run_guard(run_guard const&) = delete;
        run_guard& operator=(run_guard const&) = delete;
    };

private:
    [[noreturn]] void stop();
    [[noreturn]] void call_too_deep();
    [[noreturn]] void throw_stopped() const;
};

// Enters a chain of runs: joins the one this fiber is running for the instance, or starts a new one. Every way from
// native code into scripts (or into the compiler, which runs scripts for `consteval`) opens a scope.
class chain_scope
{
    run_control& control_;
    fiber_runs& fiber_;
    run_chain own_;
    run_chain* chain_;
    bool completed_ = false;

public:
    explicit chain_scope(run_control&);
    ~chain_scope();
    chain_scope(chain_scope const&) = delete;
    chain_scope& operator=(chain_scope const&) = delete;

    run_chain& chain() const noexcept { return *chain_; }

    // The end without an error. Throws if the chain has been stopped: a native function may have ignored the error of
    // the nested run that was stopped.
    void complete();

    // the status of the scope if it ends without complete()
    run_status failure_status() const noexcept;

private:
    static fiber_runs& this_fiber();
    bool is_outermost() const noexcept { return chain_ == &own_; }
};

// The exception being handled, as an error blob. Logs it, unless it is a cancel: that is what the host has asked for.
smart_blob current_error_blob(string_view where, run_status);

// Calls `body(chain)` in a scope of its own: the common part of the entries that report an error as a blob.
template <typename FnT>
smart_blob run_nothrow(run_control& control, string_view where, FnT const& body) noexcept
{
    try {
        chain_scope scope{ control };
        try {
            smart_blob result = body(scope.chain());
            scope.complete();
            return result;
        } catch (...) {
            return current_error_blob(where, scope.failure_status());
        }
    } catch (...) {
        return current_error_blob(where, run_status::error);
    }
}

// of the chain that ended last in the calling fiber (thread), of any instance
run_status last_run_status() noexcept;

} // namespace annium::vm
