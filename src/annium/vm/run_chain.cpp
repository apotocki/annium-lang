//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "run_chain.hpp"

#include <memory>
#include <string>

#include <boost/exception/diagnostic_information.hpp>

#include "sonia/fibers/context.hpp"
#include "sonia/logger/logger.hpp"

namespace annium::vm {

// The chains of a fiber. Fiber-local, not thread_local: a native function can suspend its fiber, and another fiber of
// the thread would take the suspended chain for its own.
struct fiber_runs
{
    run_chain* top = nullptr;
    run_status last_status = run_status::ok;
};

namespace {

// the key of fiber_runs in the fiber's storage. Not a fiber_specific_ptr: a static one would need the fiber context of
// the main thread when the process exits, after that context is gone.
char const fiber_runs_key = 0;

struct fiber_runs_cleanup final : sonia::fibers::detail::fss_cleanup_function
{
    void operator()(void* data) override { delete static_cast<fiber_runs*>(data); }
};

} // anonymous namespace

void run_control::set_limits(run_limits const& limits)
{
    std::lock_guard guard{ mtx_ };
    limits_ = limits;
}

void run_control::cancel() noexcept
{
    std::lock_guard guard{ mtx_ };
    cancel_ = true;
    for (run_chain* c = chains_; c; c = c->next_) {
        c->cancel_.store(true, std::memory_order_relaxed);
    }
}

void run_control::clear_cancel() noexcept
{
    std::lock_guard guard{ mtx_ };
    cancel_ = false;
}

void run_control::attach(run_chain& c)
{
    auto or_max = []<typename T>(T limit) { return limit ? limit : (std::numeric_limits<T>::max)(); };

    std::lock_guard guard{ mtx_ };
    c.limits_ = limits_;
    c.steps_left_ = or_max(limits_.steps);
    c.call_depth_limit_ = or_max(limits_.call_depth);
    c.nested_runs_limit_ = or_max(limits_.nested_runs);
    c.cancel_.store(cancel_, std::memory_order_relaxed);
    c.next_ = chains_;
    if (chains_) chains_->prev_ = &c;
    chains_ = &c;
}

void run_control::detach(run_chain& c) noexcept
{
    std::lock_guard guard{ mtx_ };
    (c.prev_ ? c.prev_->next_ : chains_) = c.next_;
    if (c.next_) c.next_->prev_ = c.prev_;
    if (c.stop_reason_ == run_status::cancelled) cancel_ = false;
}

void run_chain::stop()
{
    if (stop_reason_ == run_status::ok) {
        stop_reason_ = cancel_.load(std::memory_order_relaxed) ? run_status::cancelled : run_status::out_of_steps;
        steps_left_ = 0; // so every next step comes here again
    }
    throw_stopped();
}

void run_chain::throw_stopped() const
{
    throw run_stopped_error{ stop_reason_, stop_reason_ == run_status::cancelled
        ? std::string{ "the run is cancelled" }
        : "the run has taken more than " + std::to_string(limits_.steps) + " steps" };
}

void run_chain::call_too_deep()
{
    too_deep_ = true;
    throw run_stopped_error{ run_status::too_deep,
        "the function calls are nested deeper than " + std::to_string(limits_.call_depth) };
}

run_chain::run_guard::run_guard(run_chain& c)
    : chain_{ c }, call_depth_{ c.call_depth_ }
{
    c.check();
    if (c.runs_ > c.nested_runs_limit_) {
        c.too_deep_ = true;
        throw run_stopped_error{ run_status::too_deep, "the runs are nested deeper than " + std::to_string(c.limits_.nested_runs) };
    }
    ++c.runs_;
}

run_chain::run_guard::~run_guard()
{
    --chain_.runs_;
    chain_.call_depth_ = call_depth_; // an exception leaves the calls without a `ret`
}

fiber_runs& chain_scope::this_fiber()
{
    auto* ctx = sonia::fibers::context::active();
    if (void* p = ctx->get_fss_data(&fiber_runs_key); p) return *static_cast<fiber_runs*>(p);
    sonia::fibers::detail::fss_cleanup_function::ptr_t cleanup{ new fiber_runs_cleanup };
    auto runs = std::make_unique<fiber_runs>();
    ctx->set_fss_data(&fiber_runs_key, cleanup, runs.get(), false);
    return *runs.release();
}

chain_scope::chain_scope(run_control& control)
    : control_{ control }, fiber_{ this_fiber() }, own_{ control }, chain_{ fiber_.top }
{
    while (chain_ && &chain_->control_ != &control) chain_ = chain_->outer_;
    if (chain_) return;
    chain_ = &own_;
    control_.attach(own_);
    own_.outer_ = fiber_.top;
    fiber_.top = &own_;
}

chain_scope::~chain_scope()
{
    if (completed_) chain_->too_deep_ = false; // whatever hit the limit has been handled
    if (!is_outermost()) return;
    fiber_.last_status = completed_ ? run_status::ok : failure_status();
    fiber_.top = own_.outer_;
    control_.detach(own_);
}

void chain_scope::complete()
{
    if (chain_->stop_reason_ != run_status::ok) chain_->throw_stopped();
    completed_ = true;
}

run_status chain_scope::failure_status() const noexcept
{
    if (chain_->stop_reason_ != run_status::ok) return chain_->stop_reason_;
    return chain_->too_deep_ ? run_status::too_deep : run_status::error;
}

smart_blob current_error_blob(string_view where, run_status status)
{
    std::string info = boost::current_exception_diagnostic_information();
    if (status != run_status::cancelled) {
        GLOBAL_LOG_ERROR() << "Exception in " << where << ": " << info;
    }
    return smart_blob{ error_blob_result(std::move(info)) }; // an rvalue: the blob takes a copy
}

run_status last_run_status() noexcept
{
    void* p = sonia::fibers::context::active()->get_fss_data(&fiber_runs_key);
    return p ? static_cast<fiber_runs*>(p)->last_status : run_status::ok;
}

} // namespace annium::vm
