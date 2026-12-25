//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <cstdint>

#include "sonia/exceptions.hpp"

namespace annium {

// Limits of a chain of runs: an outermost run and the runs nested in it. A nested run is one that a native function,
// called by a script, starts in the same language instance (language::invoke, a callable); it continues the counts of
// the outer one. 0: no limit.
struct run_limits
{
    uint64_t steps = 0;       // a step is a call or a jump backward, so a loop takes at least one per turn
    uint32_t call_depth = 0;  // script functions that are being executed at the same time, over all the runs of the chain
    uint32_t nested_runs = 0; // runs within runs; each of them takes a part of the native stack
};

enum class run_status : uint8_t
{
    ok,
    error,        // any other error: of the script, of the compiler, of a native function
    out_of_steps, // run_limits::steps
    cancelled,    // language::cancel_runs()
    too_deep      // run_limits::call_depth or run_limits::nested_runs
};

// thrown by language::load when a limit or a cancel ended it
class run_stopped_error : public sonia::exception
{
    run_status status_;

public:
    run_stopped_error(run_status status, std::string const& message)
        : sonia::exception{ message }, status_{ status }
    {}

    run_status status() const noexcept { return status_; }
};

}
