# Bugfixes

A log of real bugs found in this codebase and how they were fixed — kept separate from `IMPLEMENTATION_NOTES.md` (which documents how subsystems are *intended* to work) so the two don't get tangled: this file is "here's something that was wrong and isn't anymore," that one is "here's how the mechanism works." Referenced from `CLAUDE.md`. Newest entries at the bottom.

## `is_struct_pattern` crashed when the argument itself was a `typename`

**File:** `src/annium/entities/struct/is_struct_pattern.cpp`

When a bare/unconstrained placeholder parameter carries `@is_struct` (e.g. `bootstrap.ann`'s `inline viable fn::get(self: @is_struct, property: ...)`), calling that function with an actual *type* (not an instance) as the argument makes the type-being-checked literally `builtin_eid::typename_` — and `typename_`'s own `get_type()` is empty/invalid (there's no "type of typename" in this system; it's the top of the hierarchy). `is_struct_pattern::try_match` called `get_entity(env, arg_type)` unconditionally on the *derived* type-of-the-argument to `dynamic_cast` it — when that derived type came back empty, this blew up.

**Fix:** guard with `if (!arg_er.is_const_result || arg_er.value() != env.get(builtin_eid::typename_))` before doing that lookup at all, leaving the result `false` for the `typename`-itself case.

Note for anyone writing a new `@concept` predicate: `numeric_pattern` (`entities/literals/numeric_pattern.cpp`) doesn't need this guard at all — it never calls `get_entity()` on the derived type, it only compares the raw `entity_identifier.value` against a fixed `builtin_eid` set via `switch`, gated by an `if (checked_type)` truthiness check, so an empty/invalid derived type just falls through to "not numeric" without ever dereferencing it. Prefer that shape (raw id comparison) over `dynamic_cast`-on-`get_entity` when the concept doesn't specifically need it — it's shorter and structurally immune to this bug.

## Pattern-constrained (`@concept`) parameters didn't penalize implicit-cast materialization, risking `ambiguity_error`

**Files:** `src/annium/functional/parameter_matcher.cpp`, `src/annium/functional/match_penalty.hpp/.cpp`

Surfaced by adding `numeric_cast`'s constexpr/runtime overload pair (see `IMPLEMENTATION_NOTES.md`'s `numeric_cast` section): `numeric_cast(300)` has two structurally viable overloads (a `runtime @numeric` one that materializes the constexpr literal, and a constexpr-only C++ pattern that doesn't), and both ended up with an equal `match_penalty`, i.e. `ambiguity_error`, because `constraint_matcher`'s `operator()(syntax_pattern const*)` branch (used for any `@concept`-carrying parameter) never folded the already-computed `has_cast` flag into its returned penalty — only its sibling `operator()(syntax_expression const*)` branch (plain `runtime SomeType`-style constraints) did.

**Fix:** in the pattern branch, `if (has_cast) { ++pattern_penalty.casts; }` before returning — mirrors the expression branch's `casts` accounting.

**A subtlety that broke on the first attempt:** copying the sibling branch's full return literal (`match_penalty{ .casts = has_cast, .cast_allowances = 1 }`, as the field was named at the time) instead of just the `casts` piece broke `tests/test-suite/match_priority.ann`'s `tesnfn0(42)` case (`fn tesnfn0(integer) => 1; fn tesnfn0(~integer) => 2;`, expects the pattern overload `~integer` to win). That field isn't a neutral "was this argument cast-eligible" counter — it's a fixed per-branch-kind marker: the type-expression branch always sets it to `1` (that branch always has a generic `implicit_cast` fallback available, whether or not it's used), the pattern branch always left it at `0` (a structural match either succeeds outright or fails, there's no generic cast fallback). That asymmetry *is* the tie-break `match_priority.ann` exercises (prefer a structural pattern match over a plain type-expression match when both have equal `casts`). Setting it unconditionally in the pattern branch too made both branches identical in every field whenever neither needed a cast, producing `ambiguity_error` instead of a clean win. Corrected to touch only `casts`.

**Follow-up rename:** the field was called `cast_allowances`, which reads like "a budget of permitted casts" — misleading enough that it caused the mistake above and would likely mislead the next reader too. Renamed to **`cast_capable_matches`** to describe what it actually is: a count of parameters, across the whole candidate, matched via a path capable of falling back to `implicit_cast` — not a tally of casts used (that's `casts`) and not a per-parameter allowance/budget.

**Test coverage added:** `match_priority.ann` gained `tesnfn4` (two `@numeric`-constrained overloads, `runtime` vs `constexpr`, competing on modifier alone) — this exact interaction (pattern-constrained parameter needing an implicit cast, competing against one that doesn't) had zero prior coverage, which is how the original silent-drop went unnoticed for as long as it did.

## `annium_to_integer` threw for every fixed-width integer or boolean source

**File:** `src/annium/library/annium_library.cpp`

Found while wiring up `numeric_cast(...) ~> integer`. The function had two *independent* `if` statements instead of an `if`/`else if`/`else` chain:

```cpp
if (arg->type == blob_type::boolean || is_basic_integral(arg->type)) {
    result = smart_blob{ bigint_blob_result(arg.as<numetron::integer>()) };
}
if (::is_floating_point(arg->type)) {
    ...
} else {
    THROW_INTERNAL_ERROR("cannot convert to integer: %1%"_fmt % arg);
}
```

For any fixed-width integer or boolean source, the first `if` computed a correct `result` — which was then discarded, because the second `if`'s `else` branch unconditionally threw (`is_floating_point` is false for those types). Only already-bigint (early-returned before either `if`) or floating/decimal sources ever actually worked.

**Fix:** made the second `if` an `else if`.

**Blast radius beyond `numeric_cast`:** `numeric_literal_implicit_cast_pattern::apply`'s runtime path (`entities/literals/numeric_literal_implicit_cast_pattern.cpp:474-476`) synthesizes a call to this same builtin (`builtin_eid::to_integer` / `__to_integer`) for *any* runtime value implicitly cast to `integer` — so this silently broke that general path too, for the same source types, independent of `numeric_cast`.

## `==` always returned `false` for numeric operands of different "families" (e.g. `f32 == integer`)

**File:** `src/annium/library/annium_library.cpp` (`annium_any_equal`)

Found via `assert_equal(__to_f32(w32), 300)` — `w32` is `i32`, `__to_f32(w32)` produces `f32` value `300.0`, compared against the bigint literal `300`: failed with "300 != 300" (right values, wrong verdict). Traced through `equal_pattern::apply()` (`functional/general/equal_pattern.cpp`) — for runtime operands it only materializes a constexpr side into *its own* natural type (not the other side's), so the comparison always bottoms out in `builtin_eid::equal` (`__equal`) → `annium_any_equal`, which used to delegate straight to `blob_result::operator==` (`sonia-prime`'s `invocation.hpp:1523-1538`). That operator gates each numeric branch on the *other* side being the same "family" (`::is_integral(rhs.type)` for the integral branch, `::is_floating_point(rhs.type)` for the floating/`float16`/decimal branches) — so any cross-family pair (integral vs. floating-or-decimal, either direction) short-circuits to `false` regardless of actual value, even though the `from_blob<T>` conversions needed to compare them correctly already exist and are used elsewhere (e.g. this repo's own `numeric_cast`).

**Deliberately not fixed in `blob_result::operator==` itself** (that would mean patching the `sonia-prime` submodule, a separate repository): its equality is intentionally an exact/strict comparison of same-representation values, not a numeric-value equality — conflating the two would be a semantic change to a lower-level, more widely-used primitive for the sake of one caller. Fixed instead at the Annium level, in `annium_any_equal`, as an explicit type-by-type dispatch (nested `blob_type_dispatch`, mirroring `blob_result_strict_equal_to`'s pattern in the same header — deliberately *not* hidden behind `smart_blob::as<T>()`/`from_blob<T>`, so every conversion actually taken is visible in the function itself) rather than a single blanket rule. Same-family pairs (any integer width vs. any integer width or bigint; any float width vs. any float width or decimal) are already correct *and* cheap via the untouched `blob_result::operator==`, so those are left alone entirely. Only a genuinely cross-family numeric pair (one integral-ish, one floating-ish) is dispatched by concrete type:

- If `decimal` is on either side: `numetron::decimal{ rv } == lv` — build an *owning* `numetron::decimal` from the integer side and compare directly via its `operator==`. This is the obvious approach, and the *first* one tried — it was abandoned partway through this investigation because `basic_decimal_view`'s `operator==`/`operator<=>` had a real, confirmed bug that made it silently wrong for exactly this case (see the "`basic_decimal_view::operator<=>` couldn't report equality..." entry below), and briefly replaced with a hand-rolled multiplication-based comparison (`annium_int_decimal_equal`) to route around that bug rather than fix it. That workaround has since been removed twice over: first by fixing the `operator<=>` bug itself in `numetron`, then by noticing there was an even more direct fix available — `numetron::decimal`'s own bigint constructor now normalizes at construction time (see below), so `numetron::decimal{ rv }` is simply correct, with no manual dispatch needed: overload resolution alone picks the right constructor for whatever numeric type `rv` happens to be (native int, bigint, float, or `float16`).
- Otherwise (a native `f16`/`f32`/`f64` against a fixed-width int or bigint): **not** `decimal_view` — see the next point — and **not** casting the integer to `double` either. Casting `i64`/`u64`/`bigint` to `double` loses precision above `double`'s 53 exact mantissa bits, so two genuinely *different* large integers can round to the *same* `double` and incorrectly compare equal (e.g. `9223372036854775808` = `2^63` and `9223372036854775809` = `2^63+1` both round to `2^63` as a `double`, since the ULP at that magnitude is already `2^11 = 2048`). Fixed by converting the *float* to an exact integer instead (`annium_float_int_equal`): check finite + no fractional part (anything else simply isn't equal to an integer — not a failure), then either range-check against native `int64_t`/`uint64_t` and compare natively, or — for a `numetron::basic_integer_view` (bigint) target, where there's no fixed range to check against — decompose the double into its exact binary value via `frexp`/`ldexp` (`annium_exact_bigint_from_double`: extract the 53-bit mantissa as an integer, then shift by the binary exponent using bigint multiplication or division, never losing precision) and compare that exactly against the bigint. A whole-number float converts this way exactly (it's already an integer value, just decomposed instead of rounded), unlike int→double.

**A second, more fundamental reason `decimal_view` can't be used for the float side either, caught while testing the fix above:** `basic_decimal_view`'s float constructor (`decimal_view.hpp`) builds its digits via `jkj::dragonbox::to_decimal(value, policy::trailing_zero::remove)` — dragonbox's *shortest round-trip* representation, the algorithm behind `to_string`-style formatting. "Shortest round-trip" means the shortest decimal string that parses back to the same double — **not** the double's exact mathematical value; for a double like `2^63.0`, where neighboring representable doubles are `2048` apart, dragonbox is free to (and does) return something like `9223372036854776000` instead of the exact `9223372036854775808`, since both parse back to the identical double. Comparing that against an *exact* integer `9223372036854775808` via `decimal_view`'s significand/exponent then (correctly, per `decimal_view`'s own semantics) reports them as different — which is right for `decimal_view`, but means `decimal_view` was never a valid tool for *exact*-value comparison of a float in the first place. This is why `annium_float_int_equal` converts the float to an integer instead of routing it through `decimal_view` at all. Test coverage: `casts.ann`'s `big_pow2`/`big_pow2_plus1`/`f_pow2` case, chosen specifically because `2^63` is exactly the kind of "round" value dragonbox would shorten.

**Third correction, after the first working version shipped: comparison must never throw for reasons tied to the compared values.** An intermediate exact-comparison version (decimal side especially) leaned on `THROW_INTERNAL_ERROR` for cases it considered "shouldn't happen in practice" (a bigint too wide to fit a native 64-bit integer paired with a `decimal`; an exponent too large to be realistic). That's wrong for an operator that's supposed to answer a yes/no question — `==` must always produce `true` or `false` for any two valid values, no matter how extreme, since a comparison throwing an unrelated-looking runtime error the first time someone compares a 100-digit bigint against a `decimal` is a much worse outcome than the *language* just not having arbitrary-precision numerics. The only acceptable reason to throw here is something unrelated to the *values themselves* (out of memory, etc.) — never magnitude, representability, or precision. `annium_exact_bigint_from_double`'s `frexp`/`ldexp` decomposition handles any finite double against a bigint of any size without ever rejecting it. The decimal side no longer has a value-dependent throw either, for a more fundamental reason than working around it case-by-case: see the "`basic_decimal_view` constructed non-canonically..." entry below — the root bug that motivated the value-dependent throw in the first place is now fixed in `numetron`. Test coverage: `casts.ann` gained `huge_bigint`/`huge_decimal` (a 24-digit bigint vs. `decimal`, well beyond native 64-bit range) and `huge_pow2_bigint`/`huge_pow2_f64` (`2^70` as bigint vs. `f64`, exercising `annium_exact_bigint_from_double` beyond `u64`'s range) — both cases that used to throw (in one intermediate version or another) and now compare correctly.

**Fourth correction: the `f_pow2`/`big_pow2` test itself was conceptually wrong**, independent of the implementation. It originally derived `f_pow2` via `numeric_cast(big_pow2)` and then asserted the cast result equals its source — but `numeric_cast` is an explicit, potentially-narrowing conversion that's allowed to change the value to fit the target type; asserting the *result of a lossy cast* equals its *pre-cast source* conflates "did the cast preserve this particular value" (not guaranteed) with "is `==` correct" (what the test was actually meant to check). Fixed by specifying `big_pow2`/`f_pow2` as two independently-chosen literals of the same mathematical value (`2^63`, exactly representable in both `u64` and `f64`) — the test now asserts what it means to assert, without relying on cast behavior at all.

**Fifth correction: the nested `blob_type_dispatch` in `annium_any_equal` didn't compile.** `blob_type_dispatch` instantiates its callback once per `blob_type` the *type system* knows about (`std::string_view`, `bool`, tuples, errors, ...), not just once per type that can actually reach the callback at runtime — the outer `::is_numeric(l->type) && ::is_numeric(r->type)` check only guarantees the *values* passed in are numeric, it does nothing to stop the compiler from instantiating the numeric-only body (`static_cast<double>(rv)`, `numetron::decimal{ rv }`, etc.) for e.g. `LDT = std::string_view`, where none of that compiles. **Fix:** added `is_numeric_dispatch_type_v<T>` (`is_integral_not_bool_v<T> || std::is_floating_point_v<T> || std::is_same_v<T, numetron::float16> || numetron::is_basic_integer_view_v<T> || numetron::is_basic_decimal_view_v<T>`) and wrapped the whole numeric body in `if constexpr (is_numeric_dispatch_type_v<LDT> && is_numeric_dispatch_type_v<RDT>) { ... } else { return false; }` — the same shape `blob_result_strict_equal_to` (`invocation.hpp`) already uses to gate its own per-type branches (there, `if constexpr (std::is_same_v<LDT, RDT>) { ... } else { return false; }`) before touching either operand. The `else` branch is unreachable at runtime (the outer guard already excludes non-numeric values), but still has to be there and has to type-check, since `if constexpr` only skips *instantiating* the untaken branch — it doesn't relax the requirement that *some* branch compile for every `LDT`/`RDT` combination `blob_type_dispatch` generates.

## `basic_decimal_view`/`basic_decimal` could hold or compare non-canonical (non-normalized) representations of the same value

**Files:** `modules/numetron/include/numetron/decimal_view.hpp`, `modules/numetron/include/numetron/basic_decimal.hpp` (submodule, `github.com/apotocki/numetron`), `modules/sonia-prime/sonia/utility/invocation/invocation.hpp` (submodule, `github.com/apotocki/sonia-prime`), `src/annium/library/annium_library.cpp`

Surfaced while testing an intermediate version of the `annium_any_equal` fix above (an earlier draft that routed *every* numeric comparison, including same-family ones, through `decimal_view`): `assert_equal(__to_u64(us8), 200)` (`us8` is `u8` value `200`) failed with "200 != 200". `from_blob<basic_decimal_view<LimbT>>`'s bigint branch (`invocation.hpp`) builds `decimal_view{ bigint_significand, exponent=0 }` directly from the raw bigint value, with **no normalization** — unlike its sibling branch for native integral types (`decimal_view_t{ dval }`), which strips trailing decimal zeros. So `__to_u64(us8)` (constructed via the *normalizing* native-integral path: `200` → significand `2`, exponent `2`) and the bigint literal `200` (constructed via the *non-normalizing* bigint path: significand `200`, exponent `0`) ended up as two different (but mathematically equal) representations of the same value.

**First fix attempt (reverted): normalize the bigint branch in `invocation.hpp` instead of fixing the actual comparison bug.** Took the safe in-place normalizing path only when the bigint fit a native `int64_t`/`uint64_t` (`basic_integer_view::is_fit<T>()`) and threw otherwise — reverted because it violated the "comparison must never throw for value-related reasons" rule established elsewhere in this same investigation (see the entry above), and because it was treating the symptom rather than the cause: normalizing every input can't be the general answer when `decimal_view` is a non-owning view that can't always afford to normalize (a bigint too wide for a native integer has nowhere to put a normalized significand without allocating storage that outlives the call). A second intermediate version worked around the bug entirely from the Annium side (`annium_int_decimal_equal`, a hand-rolled exact-multiplication comparison that avoided `decimal_view`'s own operators altogether) — also since removed, once the actual bug was found and fixed instead of routed around.

**The actual bugs, and the real fixes — three, related but distinct:**
1. `basic_decimal_view::operator<=>` (`decimal_view.hpp`) has a branch for comparing two views whose exponents differ, which scales the larger-exponent side's significand down via repeated division by `10`'s powers to align it with the other side, then compares. Its final comparison, `return operand >= rsa ? (0 <=> less_res) : less_res;`, only ever returned `less` or `greater` — never `equal` — because it conflated "the floor-divided quotient is `>= rsa`" with "the two values are equal after alignment." Those aren't the same thing: `floor(lsa / 10^r) >= rsa` merely means `lsa >= rsa * 10^r`, not `lsa == rsa * 10^r`.
2. Relatedly, dividing by `10^r` in chunks discarded each division's remainder without tracking it — so even the `less`/`greater` distinction was subtly wrong in one direction: if `lsa` was strictly greater than `rsa * 10^r` but by less than one full divisor step (`0 < lsa - rsa*10^r < 10^r`), the floor-divided quotient would land exactly on `rsa`, and the old code (seeing `operand >= rsa` from an exactly-equal quotient) had no way to tell that case apart from genuine equality.
   
   **Fix:** track whether *every* division performed while scaling (not just the last one) had a zero remainder (`bool exact`). At the end: if the aligned quotient equals `rsa` *and* every division along the way was exact, the values are genuinely equal (`std::strong_ordering::equal`); if the quotient equals `rsa` but any division dropped a nonzero remainder, the original value was strictly larger before rounding down, so it's `greater`, not `equal`; otherwise the existing `less`/`greater` logic (comparing the quotient to `rsa`) was already correct and is unchanged. `basic_decimal_view::operator==` (previously a separate, faster function that explicitly required both operands pre-normalized — `// expected normilized value`) is now just defined as `(lhs <=> rhs) == 0`, so it no longer carries that undocumented-until-this-bug precondition either; the common normalized/equal-exponent case still takes `operator<=>`'s existing fast path, so nothing gets slower.

3. Separately, and more fundamentally: the actual *producer* of the non-normalized bigint-sourced view was itself carrying an acknowledged, never-finished TODO. `basic_decimal`'s (the *owning* type, not the view) constructor from a `basic_integer_view` significand — `explicit basic_decimal(basic_integer_view<LimbT> s, basic_integer_view<LimbT> exp = {}, ...)`, `basic_decimal.hpp` — had a bare `// to do: normilize` comment sitting in its body and never normalized either. Unlike `basic_decimal_view` (a non-owning view, which genuinely can't always afford to compute a smaller significand — see point 1's context), `basic_decimal` *owns* its storage and can freely reallocate, so there was no structural reason for it to skip normalization; it just hadn't been implemented yet. **Fix:** the constructor now strips trailing decimal zeros from a local, owned copy of the significand before storing it (mirroring the loop the native-integral constructor and `basic_decimal_view`'s own integral/floating constructors already use), with a `!s` guard to skip the loop for a zero significand (the same infra-loop-forever hazard as the entry below — division-based trailing-zero-stripping on a value that's already zero never terminates unless explicitly special-cased).

**Why fixed here instead of routed around at the Annium level (as the first two attempts did):** these are genuine correctness/completeness bugs in `numetron`'s own types, not a design tradeoff or an intentionally-strict primitive (contrast with `blob_result::operator==`'s cross-family gate, which is deliberate design and stays untouched) — patching around them in Annium-level callers would leave them live for every other caller of `decimal_view`'s `==`/`<=>`/`<`/`>` or of `basic_decimal`'s bigint constructor, not just this one comparison. With both root causes fixed, `annium_any_equal`'s decimal-vs-integer branch (`annium_library.cpp`) is now just `numetron::decimal{ rv } == lv` — build the *owning* `numetron::decimal` from the integer side (its bigint constructor normalizes correctly now, so this works regardless of whether `rv` fits a native 64-bit integer) and compare directly; overload resolution alone picks the right `basic_decimal` constructor for whatever concrete numeric type `rv` is, no manual dispatch needed. `invocation.hpp`'s `decimal_view` bigint branch stays deliberately non-normalized (a non-owning view still can't safely normalize an oversized bigint in place), but its comment no longer needs to warn callers away from `decimal_view`'s own comparison operators, since those now handle non-normalized operands correctly too (point 1 above).

## `basic_decimal_view(integral value)` hung forever for `value == 0`

**File:** `modules/numetron/include/numetron/decimal_view.hpp` (submodule, `github.com/apotocki/numetron`)

```cpp
template <std::integral T>
inline basic_decimal_view(T value) noexcept
{
    uint8_t e = 0;
    while (!(value % 10)) {
        value /= 10; ++e;
    }
    significand_ = value;
    exponent_ = e;
}
```

This constructor strips trailing decimal zeros to normalize significand/exponent (e.g. `100` → significand `1`, exponent `2`). For `value == 0`: `0 % 10 == 0` is always true and `0 / 10 == 0` never changes `value`, so the loop never terminates — an infinite loop (hang), not a crash, so it wouldn't even show up as a clean test failure. This is on the path any integral source takes through `smart_blob::as<numetron::decimal_view>()` (`from_blob<basic_decimal_view<LimbT>>`'s integral branch constructs one directly from the value), so anything converting an integral `0` to `decimal`/`f16`/`f32`/`f64` — e.g. `__to_decimal(0)`, `numeric_cast(0) ~> f32` — would have hung.

**Fix:** skip the loop entirely when `value` is `0` (`significand_ = 0; exponent_ = 0;`), guarded with a simple `if (value) { ... }` around the existing loop.

**Negative values checked separately, no fix needed there:** since C++11, `%`/`/` truncate toward zero and the remainder's sign follows the dividend, so for any *nonzero* `value` (positive or negative) `|value|` strictly decreases each iteration where `value % 10 == 0`, and the loop always reaches either a nonzero, non-multiple-of-10 remainder or `value == 0` — the only actually-non-terminating case, now handled separately. E.g. `value = -300`: `-300 % 10 == 0` → `-30`, `e=1`; `-30 % 10 == 0` → `-3`, `e=2`; `-3 % 10 == -3` (nonzero) → stop, giving `significand_ = -3, exponent_ = 2` (`-3 × 10² = -300`), correctly.

**Test coverage added:** `casts.ann` gained `assert_equal(__to_decimal(0), 0)`, `assert_equal(__to_f32(0), 0)`, and `assert_equal(__to_decimal(-300), -300)` (negative *with* trailing zeros — actually exercises the loop body for a negative dividend, unlike the pre-existing `neg32 = -1` test which skips the loop entirely).

## `numeric_literal_equal_pattern`'s constexpr `==` converted every operand to `double` before comparing

**Files:** `src/annium/entities/literals/numeric_literal_equal_pattern.cpp`, plus a new primitive added to `modules/numetron/include/numetron/basic_integer.hpp` (submodule, `github.com/apotocki/numetron`)

Same underlying class of bug as the `annium_any_equal` entry above (naive `static_cast<double>` of an `i64`/`u64`/bigint loses precision above `double`'s 53 exact mantissa bits, so two genuinely different large integers can round to the same `double` and compare equal), but in the *other* `==` implementation: `compare_constexpr_literal_values`, used when both operands of `==` fold to constexpr numeric literals (`numeric_literal_equal_pattern::apply`). It converted every operand — integral, `f16`/`f32`/`f64`, and `decimal` alike — to `double` with a "simple approach" comment, then compared the two `double`s. Beyond the precision loss, the `f16` extraction was also internally inconsistent: the left operand read `.as<double>()` while the right operand read `.as<numetron::integer_view>()` from what is actually an `f16`-typed blob (`f16_blob_result`, `sonia-prime`'s `invocation.hpp`, stores a `numetron::float16`) — neither matches the real storage type. There was also a second, dead helper (`compare_constexpr_values`, a template never called from anywhere in the codebase) left half-implemented in the same file, including an `if constexpr (std::is_same_v<T, T>)` branch that's always true and makes every other branch in that template unreachable.

**Fix:** rewrote the function to categorize each operand (`integral` — every fixed-width int/bigint/`boolean`, all stored as `numetron::integer_view`; `f16`/`f32`/`f64`; `decimal`) and dispatch by category pair, mirroring `annium_any_equal`'s split: same-family pairs compare natively (`integer_view == integer_view`; `decimal_view == decimal_view`); `integral <-> decimal` builds an owning `numetron::decimal` from the integer side (exact, no dragonbox involved); `integral <-> floating` is the one pair that actually needs an exact cross-type primitive. Removed the dead `compare_constexpr_values` template entirely rather than trying to fix or wire it up — it was never reachable from any call site.

**The exact `integral <-> floating` primitive was added to `numetron` itself, not reimplemented locally a second time.** The runtime fix above (`annium_any_equal`) already had the right idea — `annium_exact_bigint_from_double`, a local `frexp`/`ldexp`-based exact bigint-from-double conversion, private to `annium_library.cpp` — but it was never reusable outside that one file. Added to `numetron::basic_integer` as a proper `template <std::floating_point T> explicit basic_integer(T value, ...)` constructor (throws for a non-finite or fractional `value`, since silently truncating would defeat the point of an "exact" constructor), plus a free `operator==(basic_integer_view<LimbT>, T)` for `std::floating_point T` built on top of it. This gives the same exactness guarantee as `annium_float_int_equal` used to provide, but as a general-purpose `numetron` primitive available to any caller — this constexpr fix and any future fix to the runtime cross-family path (see the entry further below: it turned out to still need one) can both use the same, single implementation instead of two parallel ad hoc ones.

**Verified with a standalone scratch program** (compiled and linked against just the `numetron` headers, outside the full project build) exercising `2^63` vs `2^63+1` against an exactly-representable `f64`, the same pair against `2^23`/`2^23+1` in `f32`, negative values, `NaN`, and `+inf` — all matched the exact (not naively-double-cast) expected results before the change was applied to `numeric_literal_equal_pattern.cpp`.

## `annium_any_equal`'s runtime cross-family path had regressed back to the lossy `int -> double` cast the `numetron` primitive above exists to avoid

**File:** `src/annium/library/annium_library.cpp`

Despite the entry above describing `annium_any_equal`'s cross-family `integral <-> floating` branch as already fixed (via a local `annium_exact_bigint_from_double`/`annium_float_int_equal` pair), the actual dispatch code cast the *integral* operand to `double` and compared doubles — exactly the lossy pattern both that entry and the one above it warn against. `annium_exact_bigint_from_double`/`annium_float_int_equal` were still present in the file but never called from anywhere: dead code sitting next to the bug it was supposed to prevent.

**Why the existing test didn't catch it:** `casts.ann` already had a `big_pow2`/`big_pow2_plus1`/`f_pow2` case for exactly this scenario, but as plain `let x: T = <literal>;` bindings it's constexpr-foldable, so `==` resolved entirely at compile time through `numeric_literal_equal_pattern` (previous entry) — a separate implementation that was already correct — and never reached the runtime `__equal` → `annium_any_equal` path at all. Wrapping (at least) one operand in `runtime_cast(...)` (`assert_equal(runtime_cast(f_pow2), runtime_cast(big_pow2))` / `assert_not_equal(runtime_cast(f_pow2), runtime_cast(big_pow2_plus1))`, added right after the existing constexpr case) forces the genuinely-runtime path and reproduced the false-positive `2^63 == 2^63+1`.

**Fix:** the `integral <-> floating` branches now compare via `numetron::integer_view{ lv } == rvdbl` / `rv == lvdbl` (or plain `lv == rvdbl` / `rv == lvdbl` when the integral side is already a `basic_integer_view`) — the same `numetron::operator==(basic_integer_view, T floating)` primitive `numeric_literal_equal_pattern` was moved onto in the entry above — instead of casting the integral side to `double`. `annium_exact_bigint_from_double`/`annium_float_int_equal` were removed entirely (fully superseded by the shared `numetron` primitive, and now truly unreachable rather than just unused); the manual `isfinite`/`trunc` pre-checks at each call site were also dropped since `numetron::operator==` already performs that check internally before decomposing the float. `#include <cmath>` was dropped from `annium_library.cpp` as nothing else in the file used it.

## `basic_decimal_view::operator==` no longer needs to route through `operator<=>`

**File:** `modules/numetron/include/numetron/decimal_view.hpp` (submodule, `github.com/apotocki/numetron`)

The "`basic_decimal_view`/`basic_decimal` could hold or compare non-canonical representations" entry above routed `operator==` through `operator<=>` specifically because, at the time, a bigint-sourced `decimal_view` (built directly in `invocation.hpp`, `decimal_blob_result`'s counterpart) could legitimately be non-normalized, and comparing un-aligned `(significand, exponent)` pairs directly would have missed equal values that only agreed after alignment.

That's no longer the situation the code is in: `from_blob<basic_decimal_view<LimbT>>` (`invocation.hpp:1246-1287`) now normalizes even its bigint branch before handing back a view — stripping trailing decimal zeros in owned scratch storage and only ever returning a normalized view (or throwing, for a bigint significand that still doesn't fit a native `int64_t` after stripping) — with the invariant spelled out explicitly in its own comment: "decimal_view is assumed always normalized." Every other producer (the integral and floating-point constructors, `blob_decimal_dispatch`'s raw read of an already-normalized `decimal`-typed blob) already upheld that invariant. With no remaining producer of an un-normalized view, `operator<=>`'s exponent-alignment machinery was solving a problem that no longer exists at the `operator==` call site.

**Fix:** reverted `operator==` to a direct `lhs.significand() == rhs.significand() && lhs.exponent() == rhs.exponent()`, `noexcept` again (the `<=>`-based version couldn't be `noexcept`, since aligning differently-scaled significands can allocate). Simpler and cheaper than routing through `<=>`, and correct precisely because every producer now guarantees normalized input — if a new non-normalizing producer of `basic_decimal_view` is ever added, it must normalize before handing the view to `operator==`, not the other way around.

## `virtual_stack_machine::traverse`'s `op::ecall` case decoded its operand starting one byte too early

**Files:** `modules/sonia-prime/sonia/utility/lang/vm.hpp`, `modules/sonia-prime/sonia/utility/lang/vm2.hpp` (submodule, `github.com/apotocki/sonia-prime`)

Found while designing a codegen-friendly annotation grammar for `op`'s dispatch shapes (each opcode needed to be classified as "reads a uint operand" / "not") and noticing `ecall`'s `case` didn't follow the same shape as every other operand-bearing opcode. Every other multi-byte opcode (`push`, `set`, the jump family, ...) does `size_t start_address = address++;` *before* calling `read_uint(address)`, so the varint operand is read starting one byte past the opcode byte itself. `op::ecall`'s case called `read_uint(address)` directly, with `address` still pointing *at* the opcode byte:

```cpp
case op::ecall:
    {
        size_t fn_index = read_uint(address);
        ftor(identity<op::ecall>, ctx, address++, fn_index);
        continue;
    }
```

`op::ecall == 31` (`0x1F`), whose high bit is clear, so `read_uint` reads that single byte, sees no continuation bit, and returns `31` immediately having advanced `address` by only one byte — treating the opcode byte itself as a complete (and wrong) one-byte varint. The real operand bytes `append_ecall` wrote for `fnindex >= 128` are left unconsumed and get reinterpreted as the start of the next instruction, desyncing decoding for the rest of the program. This only affects the long form (`fnindex >= 128`); the packed short form (opcode byte itself `>= 128`, handled in a separate branch before the `switch`) was unaffected and is why the bug went unnoticed — nothing in the test suite currently registers more than 128 external functions.

**Fix:** capture `start_address = address++` before decoding, matching every other operand-bearing case: `read_uint` now correctly starts one byte past the opcode, and `ftor` receives the opcode's own position (consistent with what `printer`'s `ecall` handler expects for display) instead of the already-advanced one.

## `environment::compile` never appended a trailing `ret` for a function body without an explicit `return`

**File:** `src/annium/annium_environment.cpp` (`environment::compile(internal_function_entity const&)`)

Found while designing a computed-goto dispatch form for the VM (see `vmop_proto.hpp`/`vm2.hpp`) that was going to rely on every function's bytecode being guaranteed to end in `op::ret`, to avoid a per-dispatch bounds check. Looked for where that guarantee is actually enforced and found it wasn't: `compiler_visitor::operator()(semantic::return_statement const&)` (`vm/compiler_visitor.hpp:431-447`) is the *only* place that emits `op::ret`, and it only fires for an explicit `return` statement in the source. `environment::compile` — the live top-level function-compilation entry point — used to have a matching "append a trailing `ret` if the body had no explicit return" step, but it was commented out:

```cpp
vmcvis(fn_ent.body);
//if (!vmcvis.local_return_position) { // no explicit return
//    fb.append_ret();
//}
fb.materialize();
```

(`vmcvis.local_return_position` doesn't exist on `compiler_visitor` any more either — a matching live block referencing it in `src/annium/annium.cpp` is itself dead, wrapped in `#if 0`.) Net effect: a `.ann` function whose body falls off the end without an explicit `return` compiled to bytecode with no terminator at all. `virtual_stack_machine::traverse()`'s `while (address < code_.size())` loop doesn't read out of bounds for this (functions are packed back-to-back in the same `code_` buffer), but it does fall through into whichever function happens to be compiled immediately after it and starts executing that function's bytecode as if it were a continuation of the current one.

**Fix:** unconditionally call `fb.append_ret()` after `vmcvis(fn_ent.body)`, instead of trying to resurrect the removed conditional. A body that already ends with an explicit `return` gets one extra, unreachable `ret` right after its own (a few harmless dead bytes); a body that doesn't now reliably gets exactly one terminator. Simpler and strictly safer than reconstructing "was the last emitted instruction already a `ret`" tracking, which no longer exists anywhere in `compiler_visitor` to build on.

## `consteval`'s scratch entity collided with a previous one in the entity registry

**File:** `src/annium/ast/consteval_evaluator.cpp` (`evaluate_consteval`)

Found by the user actually running the feature: a `consteval` expression sitting inside an `inline fn` (e.g. wiring `starts_with`'s existing `runtime`-only implementation up to a `constexpr` overload via `inline fn starts_with(self: ~ constexpr string, $prefix: constexpr string) -> bool => consteval starts_with(runtime_cast(self), runtime_cast($prefix));`) threw `"an equivalent entity has been already registered"` from `environment::eregistry_insert` the second time that `consteval` expression got evaluated for a distinct call-site match.

Root cause: the scratch `internal_function_entity` (see `IMPLEMENTATION_NOTES.md`'s `consteval` section) was constructed with a default `entity_signature{}` every time. `internal_function_entity` derives from `tagged_signatured_entity<resource_location>`, whose `equal`/`hash` key off `(get_tag() == location, *signature())` (`entities/signatured_entity.hpp`) — and two default-constructed `entity_signature{}`s always compare equal (same default `name`, empty fields, no result). So any two scratch entities built at the same `resource_location` (the `consteval` expression's own source location, which is necessarily shared across every distinct evaluation of that same AST node) collided in the registry.

**Fix:** give the scratch entity's signature a fresh `qname_identifier` (`env.new_qname_identifier()`) as its `name` — `entity_signature::name` participates in both `operator==` and `hash_value`, so this alone makes every scratch entity's signature (and therefore its full registry key) unique, independent of `loc` reuse. `entity_signature{}` became `entity_signature{ env.new_qname_identifier() }`, using the constructor that already exists for exactly this (`explicit entity_signature(qname_identifier qid) noexcept : name{ qid } {}`).

## `annium_invoke_object`/`annium_invoke_callable`/`annium_invoke`/`annium_get_object_property` could push a dangling reference onto the VM stack

**File:** `src/annium/library/annium_library.cpp`

Found by the user running `consteval.ann` under Valgrind on Linux: `consteval substring("hello", 1, 3)` produced garbage (`assert_equal` failed with `??? != ell`) even though the identical Windows build passed. Valgrind's actual complaint was three "Invalid read" reports pointing at a `memmove` inside `evaluate_consteval` (`ast/consteval_evaluator.cpp`), reading addresses described as "on thread 1's stack" — i.e. reading through a pointer into memory that belonged to some C++ function's local variables, well after that function had already returned.

Root cause, traced end to end: `std_object::substring` (`library/annium_std.cpp`) returns a plain `string_view` that's a slice of its own `target` argument — no bytes are copied. The registrar/reflection layer that turns that `string_view` return value into a `blob_result` (`string_blob_result(T&&, ...)`, `invocation.hpp`) does not copy it into owned storage either, *except* when the argument type is specifically an rvalue `std::basic_string`; a `string_view` return goes through untouched as a plain pointer+size reference. That `target` argument itself, by the time `substring` runs, is `args[0]` inside `annium_invoke_object`'s **local** `small_vector<blob_result, 16> args` — stack-resident storage. So the `smart_blob res` that `annium_invoke_object` computes is a raw pointer into its own about-to-be-destroyed stack frame. `annium_invoke_object` pushes `res` onto `ctx`'s (heap-resident) VM operand stack and returns — at which point `args` (and the bytes `res` points into) no longer exist. Nothing in `annium_invoke_object` (or the sibling functions with the identical `small_vector<blob_result, 16> args` + "invoke, then push the raw result" shape — `annium_invoke`, `annium_invoke_callable`, and `annium_get_object_property`, the last via the host object's own `get_property()` rather than an `args` array) ever calls `.allocate()`/`blob_result_allocate` on the result before handing it back.

This is not a bug `consteval` introduced — it's a pre-existing latent bug in the extern/host-invocation boundary that affects *any* execution path, `consteval` or ordinary runtime, whenever a host method returns a view into one of its own arguments (or, for `get_property`, its own transient state). It stayed unnoticed because ordinary bytecode execution typically consumes an `ecall` result via the very next instruction, before anything else reuses that exact stack region — undefined behavior that happens to read back the still-intact old bytes on most builds. `consteval`'s own path (`evaluate_consteval` unwinding back out through `bvm().run()`, `environment::compile()`, and the rest of the compiler before ever looking at the result) does enough intervening stack churn to reliably stomp it instead, and Valgrind's stack-poisoning makes the read fail loudly rather than silently returning old bytes.

**Fix:** `res.allocate()` (`resobj.allocate()` for `annium_invoke`) right after computing the result and before pushing it, in all four functions — `blob_result_allocate` is the existing "make this blob own independently-allocated storage" primitive, already unconditionally used this way throughout `annium_environment.cpp`'s `make_*_entity` factories, and is a cheap no-op for a blob that already owns its data (inplace or otherwise), so adding it unconditionally to these four call sites costs nothing in the common case and closes the dangling-reference window in the uncommon one.

`evaluate_consteval`'s own defensive `result_blob.allocate()` (added while this feature was designed, per `CONSTEVAL_CTFE_PLAN.md` section 3.6, before this root cause was tracked down) stays in place as defense-in-depth for whatever other host-returned view this class of bug might still be hiding behind — it's a no-op now that the actual source is fixed, for this specific case.

## `virtual_stack_machine::append_jt`/`append_jtx`/`append_jf`/`append_jfx` referenced enum values that don't exist

**File:** `modules/sonia-prime/sonia/utility/lang/vm2.hpp` (submodule, `github.com/apotocki/sonia-prime`) - `vm.hpp` has the identical, unfixed functions

Surfaced by the sonia-pygen `CustomBuild` step (added this session to generate `vm2.gen.hpp`), which parses `vm2.hpp` with real Clang and failed with `no member named 'jt' in 'sonia::vm::op'` (and `jtp`/`jtn`/`jf`/`jfp`/`jfn`). Those four member functions push `static_cast<uint8_t>(op::jt)` etc., but `jt`/`jtp`/`jtn`/`jf`/`jfp`/`jfn` are commented out of the `op` enum (`//jt = 4, jtp = 5, jtn = 6, //jf = 7, jfp = 8, jfn = 9,`) and never had a `traverse()` dispatch case either, in this file or `vm.hpp`. Their only real call sites are `compiler_visitor.hpp`'s `conditional_t`/`not_empty_condition_t` handling - both entirely inside `#if 0` blocks, in functions whose live body is just `THROW_NOT_IMPLEMENTED_ERROR(...)`. So these were dead code, not just unused: nothing reachable ever calls them, and if something did, `traverse()` has no opcode handler waiting for the bytes they'd emit anyway.

This had been silently tolerated because MSVC doesn't eagerly check non-dependent names inside an uninstantiated class template's member function bodies the way a strictly conforming two-phase-lookup implementation (Clang, here) does - `op::jt` never gets looked up at all if `append_jt` is never instantiated for any `ContextT`, regardless of whether `op::jt` actually exists.

**Fix:** commented out all four functions in `vm2.hpp`, matching the enum's own commented-out entries, rather than leaving them for MSVC's leniency to keep masking. `vm.hpp` still has the original, uncommented versions - left as is since nothing currently parses it with Clang and it isn't blocking anything, but it carries the identical landmine.

## `can_convert_constexpr_value_safely`'s `decimal_view` branch let a fractional `decimal` implicitly narrow to `integer` without loss-of-precision check

**File:** `src/annium/entities/literals/numeric_promotion.hpp`

Found via `tests/test-suite/draft.ann`'s `let i8_var: i8 = 127; let i_Res: integer = i8_var + 3.5;`. Neither operand is wrapped in `runtime_cast`, so both stay constexpr: `i8_var` is a compile-time `i8` constant, and `i8_var + 3.5` folds entirely at compile time via `numeric_literal_plus_pattern`'s constexpr branch. `strongest_numeric_type(i8, decimal)` escalates to `decimal` (the only type either side safely converts into — `decimal` doesn't safely convert to anything else, per `is_always_safe_runtime_conversion`), giving a constexpr `decimal` value of `130.5`.

Assigning that to `let i_Res: integer` then goes through `numeric_literal_implicit_cast_pattern`'s constexpr path, which calls `can_convert_constexpr_value_safely(130.5, decimal, integer)` to decide whether the narrowing is lossless. In the `decimal_view` branch of that function, every fixed-width integer target (`i8`..`u64`) correctly guards on `source_val.exponent().sgn() < 0` ("has fractional part") before checking fit — but `builtin_eid::integer` had been grouped into the same `case` as the floating-point targets (`f16`/`f32`/`f64`/`decimal`), which unconditionally `return true`. So a fractional `decimal` was treated as "always safely convertible" to arbitrary-precision `integer`, silently truncating the fractional part (`130.5` → `130`) with no `numeric_cast` required — exactly the fixed-width targets' bug, just for the one target type that had been lumped in with the wrong group.

**Fix:** split `builtin_eid::integer` into its own `case`, guarded the same way as the fixed-width integer targets: `if (source_val.exponent().sgn() < 0) return false;` before returning `true`. `draft.ann`'s line now requires (and uses) an explicit `numeric_cast(i8_var + 3.5)`, matching the existing documented truncating-cast pattern in `casts.ann` (`ni5`/`ni6`, `numeric_cast(...) ~> integer` with a fractional constexpr/runtime source).

**Follow-up: the `f16`/`f32`/`f64` targets in the same `case` group had the identical problem, just harder to trigger.** `FUTURE_WORK.md` had this filed as a separate, deliberately-deferred half of the same finding: unconditionally `return true` for float targets is wrong not just for a fractional significand but for *any* value with more significant digits than the target format's mantissa can hold (e.g. a 20-digit integral `decimal` "safely" narrowing to `f32`) — a fractional part is just the easiest-to-spot special case of "doesn't fit exactly." Fixed the same way rather than leaving it deferred: each float target now does an actual round-trip check — convert `source_val` to the candidate float type (`float16_cast`/`static_cast<float>`/`static_cast<double_t>`), then rebuild a `decimal` from that float and compare it back against `source_val` via the existing `numetron::decimal == basic_decimal_view` operator (mirrors the `numetron::decimal{ rv } == lv` pattern already used in `annium_any_equal`, `annium_library.cpp`). Equal round-trip means no precision was lost; anything else means the candidate isn't actually safe. A magnitude that overflows the target float range entirely (rounds to `+-inf`) is checked with `std::isfinite` before attempting the round-trip, since `basic_decimal`'s floating-point constructor throws for a non-finite input rather than reporting "doesn't fit" — that guard is what keeps this a `bool`-returning fit check instead of an exception escaping out of `can_convert_constexpr_value_safely`.

**Follow-up 2: the `numetron::integer_view` branch (fixed-width int / bigint sources) had the exact same `return true` for `f16`/`f32`/`f64` targets, one `case` group up.** Same root cause, different `SourceValue` branch: a bigint like `2^63+1` (the same magnitude called out in `draft.ann`'s own commented-out `f_pow2`/`big_pow2_plus1` block, and in the "`annium_any_equal`'s runtime cross-family path had regressed..." entry above, both about *equality*, not this *fit-check*) would "safely" narrow to `f64` and silently round to `2^63`. Fixed with the exact-comparison primitive built for this purpose rather than another round-trip: `numetron::operator==(basic_integer_view<LimbT>, T)` for `std::floating_point T` (see the equality-follow-up entries above) already converts a whole-number `rhs` to its exact bigint value and compares directly, and already returns `false` (rather than throwing) for a non-finite or fractional `rhs` — so `source_val == static_cast<float>(source_val)` (and the `double_t`/`f16` equivalents, the latter widening through `float` first) is both the fit-check and the safety guard in one expression, no separate `isfinite` call needed here.

## `greater_eq(a, b)` was defined identically to `less_eq(a, b)`; separately, the grammar was missing the `parameter-decl` alternative `bootstrap.ann`'s own `less_eq`/`greater`/`greater_eq` needed

**Files:** `src/annium/bootstrap.ann`, `src/annium/annium.y`

Found while reviewing a newly-added `<=`/`>`/`>=` wiring (grammar tokens `LESS_EQ`/`GREATER`/`GREATER_EQ`, `base_expression_visitor.cpp`'s dispatch to `builtin_qnid::less_eq`/`greater`/`greater_eq`, and three one-line `bootstrap.ann` compositions on top of the existing `less`/`__less`). Two independent bugs surfaced here:

1. **Logic bug (`bootstrap.ann`):** `less_eq(a,b) => !less($1, $0)` (i.e. `!(b<a)`, which is `a<=b` — correct) and `greater_eq(a,b) => !less($1, $0)` were given the *exact same body*. `greater_eq(a,b)` needs `!less($0, $1)` (`!(a<b)`, i.e. `a>=b`) — as written, `greater_eq(5, 3)` evaluated `!less(3, 5)` = `!true` = `false` instead of `true`. `greater(a,b) => less($1, $0)` (`b<a`, i.e. `a>b`) was correct. **Fix:** corrected `greater_eq`'s body to `!less($0, $1)`.

2. **Grammar gap, not actually a `bootstrap.ann` bug (`annium.y`):** all three were declared as `fn less_eq(@numeric, @numeric) -> bool` — a parameter that's just a bare `@concept` list, no name, no `runtime`/`constexpr` modifier. `ANNIUM_SYNTAX.md` already documented this form as legal (`@is_struct` alone, defaulting to the `constexpr_or_runtime_type` modifier), but `parameter-decl`'s grammar rule had no alternative actually producing it — every existing unnamed-parameter alternative required either an explicit modifier (`constraint-expression-specified-mod[mod] concept-expression-list[cpts]`) or an `UNDERSCORE`/`internal-identifier` token to attach the concept list to. So `bootstrap.ann` (loaded from an embedded resource, so this surfaces at environment-init time, not as a normal compile error) failed with `syntax error, unexpected` @`, expecting` )`` right at the first `@numeric` token, before any test file even ran. An earlier pass at this fix worked around it from the `bootstrap.ann` side — splitting `less_eq`/`greater`/`greater_eq` into `runtime`/`constexpr` overload pairs, mirroring `less`'s own pair — which sidesteps the missing grammar form but leaves it missing, and needlessly duplicates three bodies that don't actually differ between the `runtime` and `constexpr` cases (unlike `less`, whose two bodies genuinely differ: real `__less` vs. `consteval __less`).

**Fix:** added the actual missing `parameter-decl` alternative to `annium.y` — `concept-expression-list[cpts] parameter-default-value-opt[default]`, right next to the `UNDERSCORE concept-expression-list-opt[cpts] ...` case it mirrors, producing an `unnamed_parameter_name` with modifier `constexpr_or_runtime_type` (see `ANNIUM_SYNTAX.md`'s `@concept` section for the full grammar-alternative rundown). This makes the bare `@numeric` form `bootstrap.ann` was already trying to use actually parse, so `less_eq`/`greater`/`greater_eq` went back to one bare-`@numeric` declaration each (the `runtime`/`constexpr` overload-pair workaround was reverted as unneeded duplication) and still fold at compile time for constexpr calls, same as `less`. Regression coverage for the logic bug (the `a==a` boundary specifically, where the swapped-argument bug is easiest to hide) added to `tests/test-suite/comparisons.ann`.

## Unary `-x` on a numeric literal at exactly a signed type's minimum (e.g. `-128` narrowing to `i8`) failed to resolve

**File:** `src/annium/entities/literals/numeric_literal_unary_minus_pattern.cpp`

Found while adding `f16`/`f32`/`f64` `.min`/`.max` typename-properties to `bootstrap.ann` and, per the user's request, test coverage in `tests/test-suite/numeric_limits.ann` for the *existing* `bool`/`i8`/`u8`/.../`u64` `.min`/`.max` properties too -- which turned out to have had zero test coverage of their own before this, for any type, since the day they were added (`git log`/`git blame` on that block of `bootstrap.ann` predates this session entirely). `assert_equal(i8.min, -128)` failed to compile with `error resolving positional argument` pointing at the literal `128` inside `bootstrap.ann`'s own `inline fn ::get(self: ~ typename i8, property: ~ consteval .min) -> i8 => -128;` -- i.e. merely *calling* `i8.min` for the first time anywhere triggered the failure, independent of what it was being compared against. Same failure for `i16.min` (`-32768`), `i32.min` (`-2147483648`), and `i64.min` (`-9223372036854775808`) -- every signed fixed-width type's `.min`, all sharing the identical shape.

Root cause: `numeric_literal_unary_minus_pattern::try_match` resolved its single operand via `call_session.get_next_positioned_argument(exp)`, forwarding the *caller's* expected result type (here `i8`, from the enclosing function's `-> i8` declaration) straight down onto the pre-negation operand `128`. `128` alone does not fit signed `i8` (range -128..127) -- only its negation, `-128`, does -- so the operand failed to resolve before the unary-minus pattern ever got a chance to apply the negation that would have made it fit. This is the classic "`INT_MIN` literal" asymmetry (also familiar from C/C++, where `-2147483648` is technically `-(2147483648)` and `2147483648` alone overflows `int`), just surfaced here as a compile-time resolution failure instead of a silent value bug.

The sibling `numeric_literal_minus_pattern` (binary `a-b`, coexisting in the same `"minus"` qname -- arity tells the two apart) does not have this problem, and doing it right was already sitting right next to the bug: its `try_match` takes the same `expected_result_t const& exp` parameter but deliberately leaves it *unnamed* and resolves both operands with the neutral, default-constructed `expected_result_t{}` via the no-argument `get_next_positioned_argument()` overload -- letting each operand (and, for a bare literal, its natural default type) resolve on its own terms, with the caller's expected type applied only afterward, via the ordinary implicit-narrowing pipeline once the arithmetic result itself is known. That's exactly right for negation too: resolving `128` with no outer type pressure gives a constexpr `integer` (bigint) value, negating it gives `integer` `-128`, and *that* value narrows to `i8` cleanly since -128 is actually in range -- the check that matters is on the post-negation value, not the pre-negation literal.

**Fix:** matched the sibling pattern -- `expected_result_t const&` left unnamed (a no-op parameter, per the qname's `pattern::try_match` interface), and `get_next_positioned_argument(exp)` changed to the neutral no-argument `get_next_positioned_argument()`. Regression coverage for all four signed types' `.min` added to `tests/test-suite/numeric_limits.ann`.

## `annium_numeric_less`'s cross-family branches threw for NaN/infinity instead of comparing them

**File:** `src/annium/library/annium_library.cpp` (`annium_numeric_less`)

Found immediately after adding `f16`/`f32`/`f64` `.inf`/`.nan` typename-properties to `bootstrap.ann` (backed by new `__f16_infinity`/etc. externs, since neither value has a literal spelling or a safe constexpr-arithmetic construction -- see the `.min`/`.max` entries above for why `1.0/0.0` isn't an option either). `assert(!(f32.nan < 0))` failed not with a wrong boolean but with `std::invalid_argument: floating-point value must be finite`, thrown from inside `less`'s constexpr overload (`consteval __less($0, $1)`).

Root cause: two of `annium_numeric_less`'s cross-family branches -- decimal-vs-other and integral-vs-floating -- have no direct ordering primitive available (see this function's own header comment / the entry documenting its original implementation) and fall back to constructing an owning `numetron::decimal` from each operand and comparing those (`numetron::decimal{lv} < numetron::decimal{rv}`). `numetron::decimal`'s floating-point constructor throws for a non-finite input rather than reporting "doesn't fit" (a deliberate choice noted in the `can_convert_constexpr_value_safely` follow-up entries above, where it's guarded against with an `isfinite` check first). `annium_numeric_less` had no such guard -- every `numetron::decimal{lv}`/`numetron::decimal{rv}` construction in both branches assumed a finite input. This was unreachable before this session: `integer`/`decimal`/bigint values are always finite in this language, and until `.inf`/`.nan` existed there was no way to produce a non-finite `f16`/`f32`/`f64` value to reach the *other* side of either branch with.

**Fix:** added `less_involving_nonfinite(double, bool floating_is_lhs) -> std::optional<bool>` (local to `annium_library.cpp`, right after `is_numeric_dispatch_type_v`): returns the correct `<` result when the floating operand is NaN (`false`, unconditionally -- NaN compares false against everything, including itself) or +-infinity (wider than any finite value, in the direction its sign says -- `floating_is_lhs ? floating_side < 0 : floating_side > 0`), or `std::nullopt` when the floating operand is finite, signaling the caller should fall through to its existing `numetron::decimal` comparison. Both affected branches now call this first (gated by `if constexpr` on which of `LDT`/`RDT` is the native floating type) and return early on a non-nullopt result, before ever constructing a `numetron::decimal` from a value that might not be finite. The two branches that don't go through `numetron::decimal` at all -- integral-vs-integral (`std::cmp_less`/bigint `<=>`) and floating-vs-floating (`static_cast<double>` then native `<`) -- were already correct: bigints/native integers have no non-finite state to mishandle, and native `double`/`float` comparison already implements IEEE ordering (NaN false, infinity respected) without any help. Regression coverage (`+inf`/`-inf` ordering against `.max`/`.min`, self-equality, and NaN's unordered-with-everything property including itself and infinity) added to `tests/test-suite/numeric_limits.ann`.

## `<=`/`>=` returned `true` instead of `false` for any comparison involving NaN

**File:** `src/annium/bootstrap.ann`

Found by inspection, immediately after fixing `annium_numeric_less`'s NaN/infinity handling above and adding `.inf`/`.nan` test coverage: `less_eq(a,b) => !less($1,$0)` and `greater_eq(a,b) => !less($0,$1)` each negate a single `less` call. IEEE-754 defines every relational operator except `!=` as `false` whenever either operand is NaN ("unordered") -- `less` (now) correctly returns `false` for any NaN comparison in either argument position, but negating an unordered `false` produces an unordered `true`, exactly backwards. So `f32.nan <= f32.nan` and `f32.nan >= f32.nan` (and any other NaN pairing) evaluated to `true` instead of `false`.

The qname's other two operators don't have this problem, both for reasons specific to their own definitions rather than luck: `not_equal(a,b) => !($0 == $1)` (`ne`'s bootstrap.ann body) is correct because IEEE-754 *does* define `!=` as the exact negation of `==` -- it's the one relational pair where negation is the right relationship for NaN. And `greater(a,b) => less($1,$0)` is correct because it's a plain argument swap with no negation at all, so it simply inherits `less`'s already-correct NaN behavior.

**Fix:** replaced the negated-`less` bodies with an OR of two already-NaN-correct calls instead: `less_eq(a,b) => less($0,$1) || equal($0,$1)`, `greater_eq(a,b) => greater($0,$1) || equal($0,$1)`. For NaN, both operands of the `||` are `false` (per `less`/`equal`'s own already-correct NaN handling), so the result is `false`, matching IEEE-754; for every ordered value (including infinity, which is well-ordered and was never affected by this bug) the identity `a<=b ⟺ a<b ∨ a==b` still holds exactly as before. Regression coverage added to `tests/test-suite/numeric_limits.ann` (previously written to pin the old, wrong `true` result with an explicit `// BUG:` marker pending this fix -- now updated to assert the correct `false`).

## Adding `f16`/`f32`/`f64` `.pi`/`.e` surfaced a chain of five independent bugs, three of them in `numetron`'s core bigint arithmetic

**Files:** `src/annium/annium_parser.cpp`, `modules/numetron/include/numetron/decimal_view.hpp`, `modules/numetron/include/numetron/limb_arithmetic.hpp`, `src/annium/entities/literals/numeric_promotion.hpp`

`bootstrap.ann`'s `.pi`/`.e` typename-properties, like `.min`/`.max`, are plain decimal literals -- the exact decimal expansion of each width's correctly-rounded value (e.g. `f32.pi => 3.1415927410125732421875`), computed independently via .NET `BigInteger` and cross-checked by round-tripping the string back through `[float]`/`[double]`. Unlike `.min`/`.max` (which are bare *integer* literals, arbitrary-precision but with no fractional part), `.pi`/`.e` are genuine multi-digit *decimal* literals with 7-52 significant digits -- wide enough to need more than one 64-bit limb internally. Nothing in this codebase had ever exercised a decimal literal that wide before, and doing so tripped one latent bug after another, each masking the next until fixed:

1. **Parser: `make_decimal_view` called `make_inplace` on a multi-limb span.** `parser_context::make_decimal_view` builds a temporary `numetron::decimal` from the literal's source text, then needs to copy its `significand()`/`exponent()` into the compiler's long-lived arena (the temporary, and the limbs its views point into, are about to be destroyed). For the case where a part doesn't fit inplace (i.e. needs more than one limb -- exactly the `.pi`/`.e` case), it copied the limbs into the arena correctly but then called `numetron::integer_view::make_inplace(arena_limbs, sign)` to build the view over that copy -- `make_inplace` requires its span to fit within `inplace_max_size` (one limb for a `uint64_t`-limbed view) and throws otherwise, which is backwards: this branch runs precisely *because* the value doesn't fit inplace. The sibling function two lines above, `make_integer_view`, already has the correct shape for this exact split (`if (sz == 1) make_inplace(...) else basic_integer_view(span, sign)`). **Fix:** matched it -- replaced `make_inplace(arena_limbs, sign)` with the regular out-of-line span constructor `numetron::integer_view(arena_limbs, sign)` for both the significand and exponent copies. This was the first failure hit in the chain below, before any of the other four were even reachable.

2. **`numetron::decimal_view::operator T()` (floating `T`) narrowed the significand into `T` *before* applying the base-10 exponent.** `(T)significand_ * std::pow(10.0, exponent)` casts the (possibly much wider than `T`'s mantissa) significand straight to `T` first. Only accidentally exact for significands that happen to fit `T`'s mantissa already (short literals like `1.5`, or `FLT_MAX`/`DBL_MAX`, whose significant bits happen to have convenient trailing zeros) -- for a genuinely full-precision value like correctly-rounded `pi`, this loses precision the later multiply can't recover. **Fix:** rewrote the whole operator around exact bigint arithmetic -- split `significand * 10^exponent` into `significand * 5^exponent` (the only part that can require real division) times `2^exponent` (folded straight into the final binary exponent, which `std::ldexp` applies exactly, including correct overflow-to-infinity and underflow-to-subnormal/zero with no special-casing needed). A `p` (extra binary shift) is chosen so the quotient lands on exactly `numeric_limits<T>::digits` significant bits, capped so the result's exponent never drops below `T`'s smallest *normal* exponent -- avoiding a double-rounding pass when the value is actually subnormal.

3. **`limb_arithmetic::udiv` only implements a single-limb divisor** -- a genuinely multi-limb divisor throws `"not implemented"` (a real gap, not something this task fixed, since `5^k` for the exponents `.pi`/`.e` need is multi-limb past `k=27` for a 64-bit limb). Worked around, not fixed: `decimal_view::operator T()`'s new algorithm (point 2) never divides by anything wider than one limb -- `floor_div_pow5` divides by `5^k` in chunks of at most 27 factors of 5 at a time (each chunk a native/single-limb divisor, routed through the *working* fast path), using `floor(floor(a/d1)/d2) == floor(a/(d1*d2))` to stay exact, then recovers the precise remainder in one shot via multiplication + subtraction (both fully supported for any size) rather than by accumulating it through the chunked steps.

4. **`limb_arithmetic::add()`'s opposite-sign "strip equal leading limbs" loop had two independent bugs of its own**, found via a real crash (`STATUS_STACK_BUFFER_OVERRUN`) once (2) and (3) started actually exercising this path with wide, close-in-magnitude operands (subtracting `q*divisor` back from the dividend to get an exact remainder, per point 2 -- routinely two numbers that are exactly or almost exactly equal, i.e. exactly the "significant cancellation" case this loop exists for):
   - `rlimbs = rlimbs.first(llimbs.size() - 1)` reused `llimbs`'s size (already decremented by the line above) to truncate `rlimbs`, instead of `rlimbs`'s own size -- silently shrinking `rlimbs` by two elements instead of one and misaligning the two spans from the first iteration onward, corrupting the `usub_unchecked` call below it (out-of-bounds read).
   - Separately, the loop's `llimbs.empty()` guard ran *before* that iteration's shrink (and *before* `.back()` was called on the freshly-shrunk spans), not after: once the shared leading limbs run out (both operands exactly equal, or a single-limb pair whose one-and-only limbs are already equal on loop entry), `size() - 1` on an already-empty span underflows to `SIZE_MAX`, and the subsequent `.first(SIZE_MAX)` / `.back()` reads out of bounds. **Fix:** restructured the loop to check emptiness *first* (before touching size at all), read `.back()` for the next limb pair only once confirmed non-empty (still a valid read at that point), and shrink both spans (each by its own size) only after -- so every span is inspected before it's touched, and reaching empty this way genuinely does mean "every limb pair matched, value is exactly zero."

5. **`can_convert_constexpr_value_safely`'s `f16`/`f32`/`f64` round-trip check used the wrong kind of float-to-decimal conversion.** `numetron::decimal{f32v} == source_val` builds the comparison decimal via `basic_decimal_view`'s floating-point constructor, which runs Dragonbox (`external/dragonbox.h`) -- an algorithm specifically designed to produce the *shortest* decimal string that still round-trips back to `f32v`, not `f32v`'s *exact* decimal value. For `f32.pi`, `static_cast<float>(source_val)` was already exactly correct (`3.1415927410125732421875`, confirmed independently with a standalone repro against `numetron.lib`), but Dragonbox's shortened decimal for that same bit pattern (`3.1415927`, 7 digits) legitimately differs *as an exact decimal number* from the 22-digit `source_val`, even though both denote the same `f32` value once rounded -- so the equality spuriously failed and the literal was rejected as "can't cast decimal to f32," even though the conversion was actually exact. Never noticed before because every previously-tested float target either had a short enough literal, or (`FLT_MAX`/`DBL_MAX`) was reached via the *integer* branch of this same function (a completely different, already-exact code path -- see point 2's sibling `numetron::operator==(basic_integer_view, floating_point)`), not this decimal one. **Fix:** added `exact_decimal_from_finite(T value)` (`numeric_promotion.hpp`): decomposes `value` via `std::frexp`/`std::ldexp` (exact for any finite float) into an exact integer mantissa and binary exponent, then folds the binary exponent into a decimal exactly -- into the significand when non-negative, or via `2^binexp = 5^-binexp / 10^binexp` when negative (the same "split off the base-5 part" trick point 2's rewritten operator uses, just inverted) -- with no Dragonbox involved anywhere. All three float-target branches (`f16`, `f32`, `f64`) now compare against this instead.

Regression coverage for the whole chain (`.pi`/`.e` at all three widths, `e < pi`, and runtime-cast round-trips) is in `tests/test-suite/numeric_limits.ann`.

## `integer_holder`'s copy constructor could read an uninitialized `ctl_limb` when copying a zero-valued, allocated-representation source

**File:** `modules/numetron/include/numetron/basic_integer.hpp` (`integer_holder(integer_holder const&)`)

Surfaced by GCC on Linux (`-Wmaybe-uninitialized`, not reproduced by MSVC on Windows) while building `annium_library.cpp` -- the warning pointed at `inplaced_set_masks`, inlined into this copy constructor for `integer_holder<uint64_t, 1, ...>`. Not a false positive: in the "source is allocated but small enough to convert back to inplace" branch, `std::copy(rhs_limbs, rhs_limbs + rhs_ldata->size, inplace_limbs_)` only writes the first `rhs_ldata->size` elements of `inplace_limbs_` -- for `rhs_ldata->size == 0` (a zero-valued source that happens to be in the *allocated*, not inplace, representation) it writes nothing at all, leaving `inplace_limbs_` (and therefore `ctl_limb(inplace_limbs_)`, which for `N == 1` -- the only width this codebase actually instantiates -- *is* `inplace_limbs_[0]`, doing double duty as both the value and the control/size/sign bits) untouched. The very next line, `inplaced_set_masks(rhs_ldata->size, sign)`, does `ctl = (ctl & last_significand_limb_mask) | mask` -- reading that same uninitialized limb to *preserve* its current value bits before OR-ing in the new size/sign bits, mixing uninitialized garbage into what should be a clean zero value.

Whether an object can actually reach this constructor while sitting in "allocated, size 0" state (rather than already-normalized-to-inplace zero) wasn't fully pinned down here -- plausible via `add()`'s exact-cancellation result (the `{nullptr, 0, 0, sign}` sentinel this session's earlier `add()` fixes made newly, correctly reachable for wide operands -- see the `.pi`/`.e` entry above), though the specific constructor that consumes that tuple directly (`init(std::tuple<LimbT*, size_t, size_t, int>)`, a few lines below) already special-cases `!limbs` into a clean `init_zero()` before it would ever reach this state. Regardless of exact reachability, the sibling function `init_copy` (same file, ~20 lines below) faces the identical hazard for its own "convert to inplace" branch and already guards it: `if (N > sz) ctl_limb(inplace_limbs_) = 0;` right before its own call to `inplaced_set_masks`. The copy constructor had no equivalent guard.

The leftover garbage is not inert padding -- confirmed by tracing where those exact bits get read back. For `N == 1` specifically (the only width this codebase actually instantiates), `is_zero()` (same file, ~line 456) is `inplaced_size(ctl) == 1 && !(inplace_limbs_[0] & last_significand_limb_mask)`, and `inplaced_size(ctl)` (~line 345) *unconditionally* returns `1` whenever `significand_limb_count_bits == 0` -- which it is for `N == 1` (there's no spare bit to encode "0 limbs" separately from "1 limb"). So at `N == 1` there is no separate stored size tag distinguishing "zero" from "one limb": zero-ness is decided purely by whether the value-bit portion of that single limb is all-zero. A copy that leaves nonzero garbage there would make `is_zero()`/`operator bool()`/`sgn()` all incorrectly report the copy as *nonzero*, silently diverging from the original it was copied from.

**Fix:** added the same guard -- `if (N > rhs_ldata->size) integer_holder::ctl_limb(inplace_limbs_) = 0;` -- immediately before the `inplaced_set_masks` call, mirroring `init_copy`'s already-established pattern exactly.

## `equal_pattern::try_match` couldn't gather two operands whose types don't steer each other, and carried a dangling reference / wrong-error bug in the same fallback

**File:** `src/annium/functional/general/equal_pattern.cpp`

Surfaced by `assert_equal(ca5[runtime_cast(0)], 1)` where `ca5`'s element type is `integer|decimal|string`: reading through `equal($l: ~union(...), $r) => apply(to: $l, visitor: fn[$r]($value) => $value == $r);` (`bootstrap.ann:119`), `union_apply_pattern::try_match` compile-time-probes the visitor against *every* union case (`union_apply_pattern.cpp`'s "Validate that visitor can be applied to ALL types of the union") — including the `string` case, i.e. it needs `string == 1` to compile even though at runtime this array's dynamic index will never actually select that case.

`equal_pattern::try_match` tried, in order: (1) fetch RHS with LHS's type as a hint (fails: no `integer -> string` implicit cast), (2) fetch RHS untyped, then re-fetch LHS with *that* type as a hint (fails too: no `string -> integer` cast either) — and then just gave up, returning an error, even though `equal_pattern` is registered as the generic, no-type-restriction fallback for `eq` and `apply()` (below) already handles a genuine type mismatch correctly: for two consts, `lhs_er.value() == rhs_er.value()` is a plain entity-identity comparison (different types are simply different entities, so `false`); at runtime, `builtin_eid::equal` → `annium_any_equal` (`library/annium_library.cpp`) already treats mismatched blob types as unequal (`else { result = l == r; }`, `blob_result::operator==`) rather than throwing. There was already a correct `false` waiting at both ends — the compile-time argument-gathering step just never tried asking for both operands in their own natural types with no cross-steering.

**Fix:** added a third fallback tier: when both directional hint attempts fail, reuse both argument slots one more time and fetch LHS and RHS with no `expected_result_t` hint at all, accepting each in its natural type.

**A regression introduced by the first attempt at this fix, caught by actually compiling it:** the initial patch also added `call_session.reuse_argument(lhs_arg_index)` right before the existing "try to start with right argument" retry. `get_next_positioned_argument` already frees *its own* slot internally on failure (`prepared_call.cpp:377`) — LHS had succeeded, so it was never meant to be freed at that point. Freeing it anyway made it the lowest-index available slot, so the very next untyped `get_next_positioned_argument()` call grabbed LHS a second time instead of RHS — leaving the true RHS argument (`$r`) never actually consumed, which `unused_argument()` then correctly (if confusingly) reported as "more were provided". Fixed by removing that stray reuse call; the rest of the fallback chain's own explicit `reuse_argument` calls turned out to be genuinely idempotent (a `boost::dynamic_bitset::set()` on an already-set bit) and needed no changes.

**Two more bugs found in the same function while restructuring it for the above:**
- The first fallback branch recorded `lhs_descr.error()` into the alternatives list right after confirming `lhs_descr` was *valid* (the branch is entered because `rhs_descr` failed, not `lhs_descr`) — calling `.error()` on a valid `std::expected` is a precondition violation (UB). Should have been `rhs_descr.error()`.
- `lhs_arg_er`/`rhs_loc`/etc. were bound once, early, as references into the *first* `lhs_descr`/`rhs_descr` — but both get reassigned (`lhs_descr = call_session.get_next_positioned_argument(...)`, twice over) on the retry paths this function exists to handle, which destroys the previously-referenced value and leaves those references dangling. `pmd->append_arg(lhs_arg_er, lhs_loc)` at the end would then read through a dangling reference on exactly the retry paths this function was written for. Fixed by reading `lhs_descr->result` / `rhs_descr->result` / `->expression->location` directly at the point of use, after all reassignments are done, instead of binding early.

## `array_implicit_cast_pattern`/`fixed_array_get_pattern` crashed (`BOOST_ASSERT`) on a CTFE-folded constexpr array

**Files:** `src/annium/entities/array/array_implicit_cast_pattern.cpp`, `src/annium/entities/fixed_array/fixed_array_get_pattern.cpp`, `src/annium/auxiliary.hpp`/`src/annium/annium_auxiliary.cpp` (new shared helper)

Surfaced while rewriting `bootstrap.ann`'s `regex_search`/`to_integer` to use the new `consteval(condition)` guarded form (see `IMPLEMENTATION_NOTES.md`'s `consteval` section) instead of separate runtime/constexpr overloads: `size(match)` / `match[0]` on a `regex_search(...)` result called with literal (constexpr) arguments crashed with `BOOST_ASSERT(arg_data && arg_data->name == env.get(builtin_qnid::data))` (`array_implicit_cast_pattern.cpp`) and, once past that, the identical assert in `fixed_array_get_pattern.cpp`.

Root cause: a compile-time-known array can be represented two different ways, and both patterns only ever handled one of them. The common case — array literals, `fixed_array_make_pattern`, etc. — is a `data`-named `entity_signature` whose fields are the elements, one each. But a CTFE-folded array (`evaluate_consteval` → `environment::make_generic_entity`, `consteval_evaluator.cpp`) is a plain `generic_literal_entity` wrapping a raw `smart_blob` — `evaluate_consteval` deliberately never decomposes composite results into the structured form (doing so would change the folded value's own reported type, e.g. `regex_search`'s declared `[string]` becoming `string[N]` — a real alternative that was considered and rejected specifically because of that side effect). Both patterns' const-array-handling code assumed the `data`-signature form unconditionally and asserted on anything else.

**Fix:** added `const_array_element_ids(environment&, entity_identifier array_value_eid, entity_identifier element_type_eid)` (`auxiliary.hpp`/`annium_auxiliary.cpp`) — returns the array's per-element entity ids from *either* representation: the existing `data`-signature fields directly, or, for the raw-blob case, elements read straight from the blob via `blob_type_selector`/`array_size_of`/`data_of` (mirroring `annium_unfold`'s own element-reading logic, `annium_library.cpp`, but collecting entity ids at compile time instead of pushing to the VM stack — including the same `bool`-read-as-`uint8_t` care `annium_unfold` takes, since the blob storage isn't guaranteed to hold a strictly-valid `bool` bit pattern for a raw `bool*` reinterpret). Both patterns now call this once and iterate the result instead of `arg_data->fields()` directly. `fixed_array_get_pattern.cpp` additionally gained a size fix as part of the same change: for an *unsized* array type (`[string]`, no `size` field) with a constant self, `array_size` used to stay unbounded (`SIZE_MAX`, since it could only ever come from the type) — it's now refined from `const_array_element_ids`'s actual count whenever self is constant, so the index-out-of-range check is exact instead of silently unbounded for this case.

`materialize_const_blob` (`fixed_array_get_pattern.cpp`, the dynamic-index-into-constant-array path) needed no change — it already checks for a `generic_literal_entity` first and returns its blob directly before assuming any signature.

Regression coverage: `tests/test-suite/std.ann`'s existing `regex_search(target: "...", re: "...")` call (both arguments literal, so the guarded `consteval` folds it) followed by `size(match)` and `match[0]` exercises exactly this path end to end.

## New `bool_bit_and_pattern`/`bool_bit_or_pattern` overloads matched non-bool (numeric) arguments too, causing `ambiguity_error`

**Files:** `src/annium/functional/general/bool_bit_and_pattern.cpp`, `src/annium/functional/general/bool_bit_or_pattern.cpp`

Found while adding bitwise `&`/`|` support: `aa & ab` for two plain `i32` runtime values failed to compile with an `ambiguity_error` between `bit_and(bool, bool)->bool` and `bit_and(integral, integral)->auto`, even though neither operand was a `bool`.

Root cause: both `try_match` functions fetched their operands with `call_session.get_next_positioned_argument(bool_exp)`, `bool_exp = expected_result_t{ env.get(builtin_eid::boolean), ... }` — intending that as a mere "steer resolution toward bool" hint, the same shape `logical_not_pattern::try_match` uses. It is not a hint: `base_expression_visitor::apply_cast` (`ast/base_expression_visitor.cpp`) treats a non-matching `expected_result.type` as a real cast request and calls `ctx.find_and_apply(builtin_qnid::implicit_cast, ...)` — and `bootstrap.ann` declares exactly the overload that search finds for any numeric argument: `inline fn implicit_cast(@numeric) ~> bool => $0 != 0;` (line 191, the general "truthy" numeric-to-bool conversion backing `if`/`!`/`&&`/`||`). So passing `bool_exp` doesn't just steer `aa`'s resolution, it silently truthy-casts the runtime `i32` into a genuine runtime `bool` (`aa != 0`) before `bool_bit_and_pattern` ever inspects it — an initial fix that checked the argument's resulting type *after* this fetch (added, then found insufficient, in an earlier revision of this same investigation) couldn't tell the difference, since post-cast the type genuinely reads `boolean`. `logical_not_pattern` relies on exactly this conversion on purpose (`!5` meaning "is 5 falsy") and is unaffected because it's the sole overload under its qname; `bool_bit_and_pattern`/`bool_bit_or_pattern` share their qname (`__bit_and`/`__bit_or`) with `numeric_literal_bit_and_pattern`/`numeric_literal_bit_or_pattern`, so the truthy-cast let a plain `i32 & i32` match *both* overload sets, leaving two competing candidates.

**Fix:** fetch each operand with `get_next_positioned_argument()` — **no** expected-type hint at all, so no implicit-cast search is ever triggered — then check the argument's own natural type (`actual_type`: const result → `get_entity(e, er.value()).get_type()`, runtime result → `er.type()`, the same const/runtime split `numeric_literal_bit_and_pattern`/`numeric_literal_bit_or_pattern` already use) and reject with a `type_mismatch_error` unless it's already exactly `boolean`.

**Lesson for any new pattern:** `expected_result_t` passed to `get_next_positioned_argument`/`base_expression_visitor::visit` is never a passive hint — if any `implicit_cast` overload (C++-registered or, as here, `bootstrap.ann`-declared) can bridge the argument's natural type to the requested one, it *will* be silently applied. A pattern that must accept only a value already of a specific type (as opposed to "anything convertible to it") has to fetch with no type hint and check the natural type itself afterward, exactly like `numeric_literal_bit_and_pattern`/`numeric_literal_bit_or_pattern` (and every other pattern under `entities/literals/`) already do.

## `context::referify()` could hand out a pointer that a later `push`/`pushc`/`dup` invalidated

**Files:** `modules/sonia-prime/sonia/utility/lang/vm2.hpp` (submodule, `github.com/apotocki/sonia-prime`), `src/annium/vm/annium_vm.hpp`

Found while designing a language-level "reference" type on top of the VM's existing `blob_type::blob_reference`/`reference_blob_result` machinery. `vm::context::referify()` (`annium_vm.cpp`) does `variable_type& v = stack_at(index); v.referify();` — `smart_blob::referify()` (`invocation.hpp`) replaces `v`'s own content with `reference_blob_result(v)`, i.e. a blob whose payload is the raw address `&v`, meaning the address of that particular stack slot. The VM's stack (`basic_context::stack_type`, `vm2.hpp`) was `std::vector<variable_type>` — any later push past the vector's current capacity reallocates its whole backing buffer, silently invalidating every such reference taken earlier, with no crash at the point of invalidation, just a dangling read whenever the reference is later dereferenced.

**Fix:** changed `stack_type` to `std::deque<variable_type>`. Unlike `vector`, `deque` guarantees that `push_back`/`pop_back`/`resize` at the ends never invalidate references or pointers to the *other* elements (only iterators) — and every stack operation in `basic_context`/`context` (`push_on_stack`, `stack_push`, `stack_pop`, `stack_truncate`, `stack_collapse`, `set_at_stack`) only appends/removes at the back or assigns through an existing index, never inserts/erases in the middle, so this guarantee is exactly what the stack needed. `smart_blob` pin/unpin (refcounting of a blob's own out-of-line payload, e.g. string/array data) is unrelated and untouched — this fix is only about the address stability of the stack *slots* that a `blob_reference` can point into.

**Knock-on fix, `annium_vm.hpp`'s `stack_span()` (renamed `stack_subrange()`):** the only reason this compiled at all as a live (non-`#if 0`) method was that it built a `span<const variable_type>` via `stack().data() + offset` — `deque` has no `.data()` (its storage isn't contiguous), so this had to change regardless of whether anything currently exercised it at runtime. Its only *live* callers turned out to be `printer<ContextT>`'s `popn`/`collapse`/`truncatefpn` cases in `vm2.hpp` (the disassembler-style debug print path, gated behind an `#if 0`/`#elif 0`/`#else` in `virtual_stack_machine::run()` and enabled by hand when debugging bytecode) — its other two call sites (`annium_vm.cpp:164` and `:394`) are themselves already inside `#if 0` blocks, and every live caller just iterates the result to print each value, never indexes or needs contiguous storage. So the method now returns `std::ranges::subrange<stack_type::const_iterator>` — a non-owning view built directly from `deque`'s own (random-access, just not contiguous) iterators, no copy — instead of either a `span` or an owning copy, and was renamed from `stack_span` to `stack_subrange` to match what it actually returns. The three `printer` call sites needed no change beyond the earlier switch from the old `sp.front()`/`sp = sp.subspan(1)` loop (which only `span` supports) to a plain range-based `for`, since `subrange` is range-for-iterable the same way.

## `reference_blob_result` silently snapshotted instead of aliasing, breaking `ref(T)` write-through

**File:** `modules/sonia-prime/sonia/utility/invocation/invocation.hpp` (submodule, `github.com/apotocki/sonia-prime`)

Found while bringing up `ref(T)` (see `IMPLEMENTATION_NOTES.md`'s `ref(T)` section): `annium_ref_of` builds a `blob_reference` pointing at a variable's stack slot via `reference_blob_result(*target)`, intending a live alias — but a test like `fn increment($x: ref(of: i32)) { set(self: $x, value: get(self: $x) + 1); }` left the caller's variable unchanged (stayed `41`) while *reads through the reference itself* (`get(self: $x)` immediately after the `set`) correctly showed `42` — i.e. the reference was internally consistent with itself but never actually touched the real variable.

Root cause: `reference_blob_result(blob_result const& br)` calls `blob_result_allocate(&res, true)` (`no_inplace=true`) after building the raw reference blob. `blob_result_allocate`, for an out-of-line blob (which a `blob_reference` always is — its payload is a bare pointer, `inplace_size == 0`), `memcpy`s `sz` bytes (here `sizeof(blob_result) == 16`, `reference_blob_result`'s declared size) **from** `payload_ptr` **into a freshly allocated heap buffer**, then repoints `payload_ptr` at that new buffer. For `reference_blob_result`'s normal (pre-`ref(T)`) use — a one-shot, allocated *copy* of the referenced bytes for the old weak/strong-object-reference sketch (`vm::context::referify()`/`weak_create`, themselves dead code, see the `deque` entry above) — that's the intended behavior: a frozen, owned snapshot. For `ref(T)`, it's exactly wrong: it silently turns "point at the caller's variable" into "point at a private copy of what the variable held at the moment the reference was created" — every subsequent read/write through the reference operates on that copy, not the original. Both sides' behavior was self-consistent (reads see the write immediately after it, exactly as they should for the copy), which is why it looked like straightforward "the write went to the wrong address" until the copy's existence was traced through `blob_result_allocate`.

**Fix:** gave `reference_blob_result` an `allocate` parameter (default `true`, preserving existing callers' snapshot behavior) — `reference_blob_result(blob_result const& br, bool allocate = true)`, skipping the `blob_result_allocate` call when `false`. `annium_ref_of` calls it as `reference_blob_result(*target, false)`, keeping `payload_ptr` pointed directly at the target's own (deque-stable, per the entry above) address — a genuine live alias, not a copy.

## `__ref_set` registered with no declared result leaked one VM stack slot per `set(ref(T), ...)` call

**Files:** `src/annium/annium_environment.cpp`, `src/annium/library/annium_library.cpp`, `src/annium/bootstrap.ann`

Found (and fixed by the user) while testing the tuple-element `ref(of: E)` feature (see `IMPLEMENTATION_NOTES.md`'s "Referencing a tuple element" section): a test chaining several `set(...)` calls through `ref(T)` in one script (`increment`/`increment64`/`set_to_bye` on tuple-element references) eventually crashed deep inside the new `annium_ref_at` builtin with `BOOST_ASSERT: 0 == raw_sz % sizeof(T)` in `array_size_of<std::string_view>` — i.e. `annium_ref_at` read an unrelated string value from the VM stack where a tuple was expected, with no obvious defect in `annium_ref_at` or in the tuple-ref codegen itself (both traced through repeatedly without finding a discrepancy).

Root cause: `bootstrap.ann`'s `set` for `ref(T)` (`inline fn set(self: ~ref(of $T), value: runtime $T) => __ref_set(self, value);`, line 135) has no declared `->` result — its own return type is inferred by the compiler entirely from what `__ref_set(self, value)`'s call expression is declared to produce. `__ref_set` was registered as `set_builtin_extern("__ref_set(runtime, runtime)"sv, &annium_ref_set)` — no `->` clause either — which the extern-signature parser (`environment::set_builtin_extern`, `annium_environment.cpp:296`) treats as "returns nothing" (mirrored by the dead `#if 0` fallback in the same function: `sig.result.emplace(get(builtin_eid::void_), false)` when `fndecl.result` is absent). But `annium_ref_set`'s actual C++ body (`library/annium_library.cpp`) pops only the trailing `value` argument and leaves `self` (now written-through) on the stack as the call's result — deliberately, matching `annium_array_set_at`'s own "leave self as the result" convention, per its own comment. So every compiled call to `set(...)` on a `ref(T)` left one real value on the runtime VM stack that the compiler's own bookkeeping (derived from the void-declared signature) didn't know to account for — an ever-growing, silent stack drift, one extra slot per `set(...)` call, for the entire lifetime of `ref(T)` (since its very first working version).

This had been latent and harmless until now: the original `ref(T)` tests (`tests/test-suite/references.ann`) only ever called `set(...)` a couple of times right before the script ended, so the leaked slots just sat unused at the top of an otherwise-finished stack — nothing ever read past them. The tuple-element-ref feature's tests call `set(...)` (transitively, via `increment`/`increment64`/`set_to_bye`) several more times in the same script; by the fourth or fifth call the accumulated one-slot-per-call drift was enough to shift a `ctx.stack_back(N)`-relative read in unrelated, later-compiled code onto the wrong value.

**Fix:** declare `__ref_set`'s actual result — `set_builtin_extern("__ref_set(runtime, runtime)->any"sv, &annium_ref_set)`.

**Lesson for any new `extern fn`/`set_builtin_extern` registration:** the declared signature isn't just documentation or an overload-matching hint — for a builtin that's actually *called from `.ann` source* (directly or, as here, from a `bootstrap.ann` wrapper function), the declared result arity feeds straight into how the compiler generates the *caller's* code and stack accounting, so a mismatch between "what the signature declares" and "what the C++ implementation actually leaves on the stack" corrupts the VM stack silently, with the actual crash (if any) potentially arbitrarily far downstream and hard to trace back. This class of bug does *not* apply to a builtin that's only ever emitted directly by a C++ pattern via `semantic::invoke_function` and never called from `.ann` source at all (e.g. `array_at`, `ref_at`, `ref_of` — see `IMPLEMENTATION_NOTES.md`'s `ref(T)` sections — whose degenerate, return-type-less signature strings are genuinely inert, since no `.ann`-level caller's codegen ever consults them), but it very much does for anything `bootstrap.ann` calls by name.

## A `.ann` function's compiled body silently ignored the caller's own "wants a reference back" intent, because that intent wasn't part of its build-memoization key

**Files:** `src/annium/functional/basic_fn_pattern.cpp`, `src/annium/functional/internal_fn_pattern.cpp`, `src/annium/entities/functions/internal_function_entity.cpp`, `src/annium/ast/fn_compiler_context.cpp`/`.hpp`, `src/annium/environment.hpp`

Surfaced by the struct-field-reference overloads in `bootstrap.ann` (`get(self: ~ reference ref(of @is_struct), property: ...) => get(self: tuple_of(self), property: property);` and the mirroring `set(...)`): `let yref = ref(p.y);` failed with `ref`'s own type-mismatch error ("an addressable value (a reference could not be taken)"), even though the exact same overload correctly returned a *value* for a plain `p.y` read a few lines earlier.

**Root cause, two layers deep:**

1. Every `.ann`-declared function is compiled **once per distinct call signature** and cached (`internal_fn_pattern::try_match`, keyed by `indirect_internal_function_entity{signature, location}`, `eregistry_find_or_create`). But whether this particular struct-get overload's body should keep a reference (from the nested `get(self: tuple_of(self), property: property)` delegation) or dereference it depends entirely on the *caller's own* `exp` (`expected_result_t::modifier`/`type` — "does the code around this call site want a reference back") — a hidden input that drives what the compiled body actually does but was never part of the signature used as the cache key. The very first call site to reach a given overload (here, the plain `assert_equal(p.y, 2)` read, which doesn't want a reference) silently decided the compiled behavior for every later call to the identical overload — including `ref(p.y)`, which does.
2. The fix — tag `entity_signature.result`'s otherwise-unused field name with a reserved marker identifier (`builtin_id::result_wants_reference`, `environment.hpp`) whenever the caller wants a reference back, so the two cases hash/compare unequal in `entity_signature::operator==`/`hash_value` (which do include `.result`, despite `signatured_entity.hpp`'s adjacent comment about result-less signatures) — was applied only in `basic_fn_pattern::try_match`'s `rpattern`/`rexpr` branches (the paths that set `call_sig.result` for a function declared with an explicit `-> Type`/`~> Pattern`). It silently did nothing for these two overloads specifically, because `fn::get(...) => expr` (no explicit `->`/`~>`, confirmed via `annium.y`'s `fn-decl` grammar production) leaves `result_` as the `nullptr_t` ("auto", inferred entirely from the body during the real build) alternative — neither branch runs, `call_sig.result` stays `nullopt` regardless of the marker, and `eregistry_find_or_create` kept finding the *first* build (whichever caller happened to trigger it) for every later call, marker or not. Confirmed empirically with temporary logging in all four files above (a `CACHE HIT` on the already-built, non-reference instance even when the second call's own `exp` clearly wanted a reference) after static reasoning alone couldn't explain why the marker-tagged rebuild wasn't happening.

**Fix:** in `basic_fn_pattern::try_match`, after both existing branches, add a fallback: if `call_sig.result` is still empty and a reference is wanted, attach a marker-only field (`call_sig.result.emplace(result_name, entity_identifier{}, false)` — name set, no resolved type, since the real type isn't known until the body is actually built) purely to keep the two builds from colliding in the cache. Then, in `internal_function_entity::build()`, read the marker (`result.name() == builtin_id::result_wants_reference`) into `fn_compiler_context::result_wants_reference` **unconditionally**, not gated behind `result.entity_id()` being set — the marker-only field has no `entity_id()` by construction, so that gate would have silently discarded exactly the flag it exists to carry. `fn_compiler_context::append_return()` then requests the real return expression via `value_modifier_t::runtime_reference` instead of the default `constexpr_or_runtime_value` whenever the flag is set, letting the nested reference-aware delegation (`tuple_get_pattern`, reached through `get(self: tuple_of(self), property: property)`) keep the reference instead of dereferencing it.

**Lesson:** any input that affects a `.ann` function's *compiled body* — not just its parameter types — has to be reflected in the memoization key, and "does `result_` hold an explicit type/pattern, or is it inferred from the body" is not a detail that can be assumed uniform across `.ann` declarations when adding such a key: the two declaration styles (`-> Type => expr` vs. bare `=> expr`) go through genuinely different code paths in `try_match`, and a fix aimed at one silently no-ops on the other.

**Superseded, same session:** the marker-on-`.result` fix above was replaced by a more general mechanism — exposing the caller's intent as an ordinary compiler-injected parameter (`__result_wants_reference: bool = __call_wants_reference`) instead of tagging the signature directly, which sidesteps this bug's root cause entirely (the flag becomes part of `entity_signature::fields_` via the normal argument-matching path, with no dependency on whether `result_` is pattern/expression/auto) and additionally lets `self`'s own reference-taking become conditional (`~ reference(EXPR)`). See `IMPLEMENTATION_NOTES.md`'s `ref(T)` section for the current mechanism; the bug and its first fix above remain an accurate account of what was wrong and why the naive fix wasn't enough.

## A parameter resolved via its default value left `constraint_matcher::arg_descr` uninitialized, crashing on dereference

**File:** `src/annium/functional/parameter_matcher.cpp`

Surfaced by adding the `__result_wants_reference: bool = __call_wants_reference` parameter above: the build crashed inside `parameter_matcher::match`, dereferencing `cmatcher.arg_descr.expression` where `expression` held garbage, not null.

**Root cause:** `constraint_matcher::arg_descr` (`prepared_call::argument_descriptor_t`: `name`, `expression`, `result`, `arg_index`, `has_been_casted`) has no default member initializers. `retrieve_next_argument()` only populates it when `prepared_call::session::use_named_argument`/`use_next_positioned_argument` actually finds a matching argument at the call site; when nothing is found (the ordinary case for a parameter nobody ever passes explicitly, like this one or the long-standing `location: string = __call_location`), those functions return `false` without touching `arg_descr` at all, leaving it exactly as it came off the stack. The "try default value" branch of `parameter_matcher::match` never wrote to `arg_descr` either — it only set `arg_er`/`has_cast`/a local `argindex` — so control fell through to `functional_match_descriptor::append_arg`'s unconditional `cmatcher.arg_descr.expression->location`, dereferencing uninitialized memory.

This is not new-code-only: it applies equally to any existing defaulted parameter (`__call_location`-style ones included). It's classic latent UB — apparently harmless for as long as whatever garbage ended up in `arg_descr.expression` happened to be dereferenceable, until adding one more parameter shifted stack contents enough to turn it into an actual crash.

**Fix:** in the default-value branch, explicitly set `cmatcher.arg_descr.expression = default_expr` (the default value's own expression, which has a real, meaningful `.location`) and `cmatcher.arg_descr.name = annotated_identifier{}` before falling through to the shared penalty/`append_arg` code below.

**Not fixed, same class of risk:** the variadic path's error branch (`if (res.error()) { call_session.reuse_argument(cmatcher.arg_descr.arg_index); ... }`) reads `arg_descr.arg_index` after a failed `use_next_argument()` call in a similar way; it wasn't exercised by this session's change and wasn't independently verified either way, so it's flagged here rather than touched.

## Failed-call diagnostics never pointed at the call site itself

**Files:** `src/annium/functional/parameter_matcher.cpp`, `src/annium/functional/functional.cpp`

Reported against `write_through_nested($rr: ref(of: ref(of: i32)), delta: i32)` (a `$`-prefixed positional parameter followed by a name-only one) called as `write_through_nested(qr, 10)`: `delta` has no `$`, so it's name-only and `constraint_matcher::do_retrieve_next_argument()` looks it up only via `use_named_argument("delta", ...)` — a positionally-passed `10` is invisible to that lookup. The whole diagnostic chain ended up anchored entirely inside the *declaration*: `parameter_matcher::match`'s `missing required argument` error used only `param_name.location` (`delta`'s own location in the signature), and its "required by" cause, `pattern_match_error`, is `located()` at `pattern_.location` — the candidate's own declaration too. Nothing in the chain carried `call_location` (the actual call expression), so the printed error never showed *which call* was wrong, even though `functional::find` has `call_location` in scope throughout.

**Fix:** in `functional::find`, the single-failed-alternative path used to just forward `err.alternatives.front()` (the bare `pattern_match_error`) straight through. Changed it to wrap that (or the `alt_error` for multiple failed alternatives) in a new outer `basic_general_error` located at `call_location` with description `"can't match the function call"`, via `append_cause` — giving the standard `error_printer_visitor::print_chain` machinery one more "required by" frame that finally lands on the call expression itself, so the chain now always bottoms out at the call site instead of stopping at the declaration.

**Tried and reverted, same session:** also had `parameter_matcher::match`'s `is_required_value()` branch peek `call_session.unused_argument()` (a non-destructive check) and, if the call had an unclaimed argument sitting around (the common case: passed positionally to a name-only parameter, so `use_named_argument` never saw it), pass its location as `basic_general_error`'s `refloc` — which prints as a bare `: see <location>` addendum, the same mechanism `identifier_redefinition_error` uses to point at a prior declaration. Reverted: unlike `identifier_redefinition_error`'s use (where "see" is self-explanatory — it's obviously pointing at the earlier declaration of the same name), `refloc` has no room for its own explanation, so this just pointed at e.g. the stray `10` with no indication of *why* it's relevant (that it's unnamed and so invisible to this name-only parameter) — net confusing rather than helpful, and redundant besides once the call-site "required by" frame below shows the whole call for the reader to inspect themselves.

**Follow-up, same session:** with the call-site frame in place, the middle `pattern_match_error` frame (declaration location + its printed signature, e.g. an unreadable internal placeholder like `($rr $0: CALL(ref)(args), delta: i32)->auto`) turned out to add nothing when there's only one candidate pattern — there's nothing left to disambiguate once the call site is shown and the leaf error already points inside that same declaration. In the `err.alternatives.size() == 1` branch, unwrap it and keep only `err.alternatives.front()->cause()` (the pattern_match_error's own cause, which is always set — it's constructed from `match_descriptor.error()`) instead of the `pattern_match_error` itself. Left untouched for the genuine multi-overload case (`alt_error` branch): there, each candidate's declaration/signature is exactly what tells the failed overloads apart.

**Second follow-up, same session:** for the multi-candidate case, that disambiguating role only works if every leaf error actually carries a location tied to its own candidate's declaration — and some didn't. `constraint_matcher::operator()(syntax_pattern const&)` (the `@concept`/structural-constraint branch, used for e.g. `typename_value`/`constexpr_not_a_typename_value`/`runtime_type`/`constexpr_type` modifier mismatches) built its `type_mismatch_error`s with only the call-site argument's location (`arg_descr.expression->location`) and no `refloc` back to the declaration at all — `type_mismatch_error` has always accepted an optional 4th `refloc` parameter, it just wasn't being passed here. Fixed by passing `pd.name().location` (the parameter's own declaration location) as that 4th argument at all four call sites (`parameter_matcher.cpp` lines ~99/104/108/113). The neighboring "cannot match argument pattern" wrapper (built when the constraint is itself a structural sub-pattern, e.g. a nested `ref(of: ...)`/struct/tuple shape) had the opposite gap — it was already located at the declaration (`param_name.location`) but carried no `refloc` back to the call-site argument — so it now also passes `arg_descr.expression->location` as its `refloc`. Both are now dual-located, matching the pairing `constraint_matcher::operator()(syntax_expression const&)`'s `value_mismatch_error` and the top-level "cannot match argument"/"missing required argument" errors already used.

**Scope note:** this only covers `basic_fn_pattern`'s own matching path (ordinary `.ann` `fn` declarations) — other builtin pattern kinds (struct/tuple/ellipsis/ref patterns under `entities/`) construct their leaf errors independently and weren't audited for the same gap, so the `pattern_match_error` wrapper still can't be safely dropped for the multi-candidate case in general. See `FUTURE_WORK.md`'s "Audit non-`basic_fn_pattern` matchers' leaf errors for a declaration `refloc`" entry.

## `get()`/`set()` corrupted a genuinely nested `ref(of: ref(of: T))` instead of unwrapping exactly one level

**Files:** `src/annium/library/annium_library.cpp` (`annium_ref_get`), `modules/sonia-prime/sonia/utility/invocation/invocation.hpp` (`smart_blob::operator=`, both overloads), plus a new shared `deref_one_level()` helper in the latter.

Surfaced while adding test coverage for `ref(T)` item 4 (nested references, now `RESOLVED.md`'s entry of that name — it was still an open `FUTURE_WORK.md` item at the time): `get(self: rr)` for `rr: ref(of: ref(of: i32))` should yield the `ref(of: i32)` value one level in, per `get(self: ~ref(of $T)) -> $T`'s own single-unwrap contract. Instead `qa` (the innermost `i32`, reached through `rr`'s target's target) came back unchanged after a write meant to reach it — `assert_equal(qa, 15)` failed with `5 != 15`.

**Root cause:** `annium_ref_get` implemented `get()`'s single-level unwrap by calling `unref()` (`invocation.hpp`), which chases through *every* chained `blob_reference` level down to a non-reference — correct for every case this ran against before nested `ref(T)` existed (a chain was never more than one level deep in practice), but wrong once `self` can genuinely be `ref(of: ref(of: T))`: it collapsed straight past the middle `ref(of: i32)` to the innermost `i32`'s raw bytes and `reinterpret()`'d them as if they were the (nonexistent) reference value `$T = ref(of: i32)` was supposed to be — a corrupt `blob_result` whose `type` tag no longer matched its actual bytes. The next read through that corrupted value (`get()` on it, expecting a real `blob_reference`) treated the raw `i32`'s bit pattern as a `blob_result*` pointer and crashed with an access violation at the address equal to the `i32`'s own value (e.g. `0x1e` for `30`) — not just a wrong result, a dereferenced-garbage-pointer crash.

The same bug existed on the write side: `annium_ref_set` → `smart_blob::operator=`'s write-through branches (`is_ref(type)`, meaning `*this` holds a `blob_reference`) also called `unref(*rhs)` on the incoming `value` before storing it — correct when `$T` is a plain scalar (there `rhs` is never itself ref-typed, so `unref` is a no-op identity), wrong when `$T` itself is `ref(of: U)`: `rhs` is then a genuine reference *value* that belongs in the target slot as-is, and fully resolving it first stored the referenced scalar's raw bytes in a slot the type system still believed held a `blob_reference`, corrupting it the same way.

**Fix:** added `deref_one_level(blob_result const&)` next to `unref()`/`unref_ptr()` in `invocation.hpp` — identity for a non-reference `val`, `load_raw_ref()` for a raw-scalar reference (the genuinely terminal case, unchanged from `unref()`), and *exactly one* `data_of<blob_result>()` hop otherwise (no further chasing). `annium_ref_get` now calls this instead of `unref()`. For the write side, the fix is the opposite shape: `smart_blob::operator=`'s two write-through branches no longer call `unref()`/`deref_one_level()` on `rhs` at all — they just copy `*rhs` verbatim (the `&&` overload's `is_ref(rhs->type)` branch, which used to `unref()`-then-repin as though aliasing a shared target, was collapsed into the same plain transfer the non-ref case already did, since `rhs` there is a moved-from temporary being stolen wholesale either way, ref-typed or not). Both fixes were verified against a deliberate crash repro (`repoint_via_set` in `tests/test-suite/references.ann`'s "nested references" section) before and after, plus a full test-suite run to confirm no regression for every pre-existing (non-nested) `ref(T)` case, where `deref_one_level`/plain-copy is provably identical to the old `unref()`-based behavior.

**Not fixed, out of scope:** `smart_blob::operator=`'s third branch (`is_raw_ref(*this)`, `write_through_raw_ref(*this, unref(*rhs))`) still calls `unref()` unchanged — a raw ref's target is always a packed native scalar (never itself a further reference; nesting is a heap/blob-level `ref(T)` concept, not something the packed-tuple/array optimization can represent), so `unref()` and `deref_one_level()` are provably equivalent there and there was no bug to fix.

## A call resolved before its callee was built could invoke a function whose body never pushed a result

**Files:** `src/annium/functional/internal_fn_pattern.cpp`, `src/annium/entities/functions/internal_function_entity.hpp/.cpp`, `src/annium/ast/fn_compiler_context.cpp`

`internal_fn_pattern::apply()` resolves a call to an `internal_function_entity` that may not be built yet — building is lazily deferred whenever the call passes at least one genuinely runtime argument (`mut_arg_cnt != 0` skips the eager-build check at the top of `apply()`, unlike a call whose arguments are all constexpr-matchable, which always forces the build first). When the callee isn't built yet, `apply()` has no way to know whether the callee's result will turn out to be constexpr, so it unconditionally emits a `semantic::invoke_function` node, committing the surrounding code to a real runtime call that leaves a value on the stack.

Later, when the callee actually gets built, `fn_compiler_context::finish_frame` could discover the body reduces to a compile-time constant (`const_value_result`) and took an unconditional early-return shortcut that skipped generating any code to materialize/push that constant — regardless of whether the function had runtime parameters (`fent.arg_count() > 0`) or other side effects that meant it would still actually be invoked via a real `call`/inline expansion at the final codegen dispatch (`compiler_visitor_base::operator()(semantic::invoke_function const&)`, which only skips the call entirely when `is_empty() && arg_count()==0`). The result: the call site already-committed to expecting a pushed return value, but the callee's compiled body ended up doing nothing but `ret` — a stack imbalance at runtime.

Declaring the function `viable` sidesteps this (it forces the build during `try_match`, before `apply()` ever runs), but isn't a general fix — the bug can surface for any non-viable function whose body happens to reduce to a constant while the function still has runtime parameters.

**Fix:** track whether some call site actually observed the callee pre-build and committed to a real runtime call (`internal_function_entity::mark_runtime_committed()`, called from `internal_fn_pattern::apply()`'s `!fne.is_built()` branch — the branch that emits `invoke_function` without knowing const-ness yet). `finish_frame`'s `const_value_result` branch now only takes the no-codegen shortcut when `!fent.is_runtime_committed()`; otherwise it still reports the result as const (so downstream/future callers that see the already-built function can keep treating it as a compile-time constant), but generates a real `implicit_cast`-based materialization of the constant into a runtime push for every return statement, and reports the entity as non-empty so the final codegen dispatch actually emits the call. A function that's never observed pre-build (including every `viable` function, and any ordinary function whose only calls all happened to pass constexpr-matchable arguments) is unaffected and keeps the original zero-codegen shortcut — no regression for the common case, including a side-effecting-but-constexpr-returning function with no runtime parameters (that case was never actually buggy: such a function is *always* eager-built at its first, necessarily-0-arg call, so no caller can ever commit to it pre-build in the first place).

## `let val = <call with side effects that folds to a constant>;` silently dropped the side effect

**File:** `src/annium/ast/declaration_visitor.cpp` (`operator()(let_statement const&)`)

Found via `viable fn foo(i32) -> integer { print("foo(i32) called"); return 123; }` followed by `let val = foo(runtime_cast(1));`: the `print` never ran. A non-`viable` `foo` with the same body *did* print, which was the tell — the difference is exactly whether `foo` gets built (see the previous entry) before or after this call site's `apply()` reads its `result`, which decides whether `is_const_result` comes back `true` (viable: built early, genuinely constexpr) or `false` (non-viable, `mut_arg_cnt != 0`: build deferred, still-provisional declared type).

`internal_fn_pattern::apply()` unconditionally links the `invoke_function` node it emits into the caller's *local* expression list (`env().push_back_expression`, an immediate `list.push_back`) — that part was never the problem. The break is one layer up, in how `let_statement` consumes the resulting `syntax_expression_result`: for the single-result case it hand-rolled its own const/non-const split instead of calling the existing `fn_compiler_context::append_result`/`append_result_inplace` helper, and the `is_const_result` branch did only `ctx.push_scope_constant(ld.aname, er.value())` — never touching `er.expressions`. Those expressions (the `invoke_function{foo}` node, still only living in the `let`-statement's own local scratch `managed_expression_list`) are never spliced into `fn_compiler_context::expression_store_`/`expressions()` (the function body actually being compiled) unless something calls `append_expressions` on them — which only happened on the non-const path. The scratch list, and everything still sitting in it, is simply discarded when the local goes out of scope. `append_result_inplace` (used correctly by the non-const path, and by `internal_function_entity`'s own return-value handling) already gets this right: it calls `append_stored_expressions`/`append_variables`/`append_expressions` *unconditionally*, before branching on `is_const_result` for the final name binding — the `let_statement` code just didn't reuse it for the const branch. The multi-result (tuple-destructuring `let`) loop a little further down had the identical shape of bug, for the same reason.

**Fix:** in both spots, call `ctx.append_result_inplace(el, er, annotated_identifier{})` (empty name so it only flushes queued expressions/temporaries/branches and does no scope binding of its own) before doing the existing constant handling (`push_scope_constant(...)` / `result_sig.emplace_back(...)`).

**General lesson:** `is_const_result == true` means "the *value* is known at compile time," not "evaluating this expression had no runtime effects" — any code that branches on `is_const_result` to decide whether to bother with the runtime side (like this `let_statement` code did) must still unconditionally flush `er.expressions`/`temporaries`/`branches_expressions` first. Prefer routing through `append_result`/`append_result_inplace` rather than re-deriving the const/non-const split by hand, exactly to avoid dropping this.

## A `struct` declaration was never reachable inside a function body — only `enum` was

**File:** `src/annium/annium.y`

`annium.y` keeps two parallel statement-list grammars: `statement`/`statement_any` (top-level only) and `finished-statement`/`infunction-statement` (used by `braced-statements`, i.e. actually reachable inside a function body — `infunction-statement-set` chains `infunction-statement`/`finished-statement`, and `finished-statement` is *also* the shared piece top-level's own `finished-statement-any` draws from). `ENUM enum-decl` was wired into `finished-statement` — reachable from both scopes. The real, currently-used struct syntax (`STRUCT struct-decl`, i.e. `struct Name => (fields);` or `struct Name(params) => (fields);`) was wired only into the top-level-only `statement:` nonterminal; `finished-statement` still carried two *commented-out* alternatives for an old, unused `STRUCT qname braced-statements` shape, never updated to the real grammar. Net effect: `struct Name => (fields);` inside a function body was a plain syntax error ("unexpected STRUCT, expecting `}`") — found via `tests/test-suite/nested_declarations.ann`, written to check whether struct/enum declarations nested inside a function body would trip up `declaration_visitor`'s two-pass forward-registration (they don't — see `IMPLEMENTATION_NOTES.md`'s "Function declarations & call dispatch" section — the bug was purely that the parser never let a nested `struct` reach that machinery in the first place).

**Fix:** moved `| STRUCT struct-decl[struct] { $$ = statement{ std::move($struct) }; }` from `statement:` into `finished-statement`, right after the existing `ENUM enum-decl` alternative — mirroring how enum was already placed. The old alternative also had to be **removed** from `statement:` rather than just duplicated: since `finished-statement` is drawn on by both `statement_any` (top-level) and `infunction-statement-set` (in-function), leaving `STRUCT struct-decl` in *both* `statement:` and `finished-statement` would have given top-level struct declarations two different derivations for the same input — a reduce/reduce conflict, not just redundancy. With the move, `struct` (like `enum`) now has exactly one production path, reachable from either scope.

**Not yet regenerated/verified by this session** (the checked-in `annium.tab.cpp`/`.hpp` still reflect the pre-fix grammar) — regenerating via bison and confirming no new shift/reduce or reduce/reduce conflicts appear is left to the user, per this project's standing rule that grammar/build verification isn't done unprompted.

## A failed `internal_function_entity::build()` was silently retried, crashing on a real C++ exception instead of a graceful error

**File:** `src/annium/entities/functions/internal_function_entity.cpp`

Found once the grammar fix above made `struct`/`enum` reachable inside a function body (`tests/test-suite/nested_declarations.ann`): if compiling a function's body failed partway through — anything from `forward_declaration_visitor::apply(sts_)`/`declaration_visitor::apply(sts_)` returning an error — `internal_function_entity::build()` (the no-arg overload) just propagated that error back up and returned, without recording anywhere that this entity's build had already been attempted and failed. If something later called `.build()` on the *same* entity again (a real, reachable path — e.g. a second call site resolving the same function, or overload-resolution backtracking retrying a candidate), it re-ran `forward_declaration_visitor` from scratch over the same `sts_` — which re-registers every top-level name it finds (struct/enum shells, nested `fn` patterns) into the entity registry a second time. `entity_registry::insert` (`modules/sonia-prime/sonia/utility/lang/entity_registry.hpp`) throws `THROW_INTERNAL_ERROR("an equivalent entity has been already registered")` — a real, uncaught C++ exception, not a graceful `error_storage` — for anything already registered by the first, abandoned attempt, crashing the process instead of surfacing the *original* compile error.

**The fix pattern already existed, just not everywhere it needed to.** `internal_fn_pattern::try_match` (`functional/internal_fn_pattern.cpp:45-54`) already guarded correctly: check `is_built()` first (return success if so), then check the entity's own `build_errors` field (`error_storage`, i.e. a `shared_ptr<error>` — cheaply copyable) and reuse it instead of calling `build()` again if a prior attempt already failed. But this check lived at the *call site*, not inside `build()` itself — and three of the four places that call `internal_function_entity::build()` (`annium.cpp`, `entities/callables/to_callable_implicit_cast_pattern.cpp`, and `internal_fn_pattern::apply()`'s own second call site, distinct from its `try_match`'s) never applied it, each just calling `fne.build()` directly and trusting it to be safely repeatable.

**Fix:** centralized the guard inside `internal_function_entity::build()` (the no-arg overload every external caller already funnels through) instead of relying on every call site to remember it: `if (is_built()) return {}; if (build_errors) return build_errors;` before doing any real work, and the actual build's result is now unconditionally stored into `build_errors` before being returned. This makes repeated calls to `build()` on the same entity idempotent — first real attempt runs and caches whatever it produces (success or failure), every call after that is a cheap state check — structurally, not by convention, so a future fifth call site can't reintroduce this by simply forgetting to check first.

## A native `functional::pattern` that never sets `match_penalty` permanently shadows an equally-viable `.ann`-declared overload, with no `ambiguity_error`

**Files:** `src/annium/entities/union/union_to_string_pattern.hpp/.cpp` (removed), `src/annium/functional/match_penalty.hpp/.cpp`, `src/annium/functional/parameter_matcher.cpp`, `src/annium/functional/pattern_matcher.hpp`

While retiring `enum_entity` (see `IMPLEMENTATION_NOTES.md`'s "Retiring `enum_entity`" section), a native replacement for `enum_to_string_pattern` (`union_to_string_pattern`, pushed onto the same `to_string` functional `bootstrap.ann` already had an `inline fn to_string(~union(...))` overload on) was registered alongside that pre-existing `.ann` overload — expecting the compiler to either flag the two as ambiguous or pick between them by genuine specificity. Neither happened: the native pattern *always* won, silently, making the `.ann` overload permanently unreachable dead code with no diagnostic at all.

**Root cause:** `functional::find`'s (`functional/functional.cpp`) tie-break between same-weight-tier candidates compares each one's `match_descriptor->penalty` (`match_penalty`, `functional/match_penalty.hpp`) via `operator<=>` — strictly-better replaces the current best, equal appends to `alternatives` (multiple entries there is what actually triggers `ambiguity_error`). The `.ann` overload's `~union(...)` parameter is a structural pattern with a `...` placeholder, so matching it genuinely increments `match_penalty::placeholders` (`functional/pattern_matcher.hpp:51-54`). `union_to_string_pattern::try_match`, by contrast, built its `functional_match_descriptor` via the plain base constructor and never touched `penalty` at all, leaving `placeholders` at its default-constructed empty state. `match_penalty`'s comparator (`match_penalty.cpp:25-30`) treats a shorter (here, empty) `placeholders` vector as *strictly better* than a longer one — so the native pattern's untouched, all-zero penalty beat the `.ann` overload's honestly-computed one on every single call, regardless of which was actually the more specific match for the argument at hand. Not a tie (which would have surfaced as `ambiguity_error` and been caught immediately) — a silent, permanent, wrong-direction win.

**Fix:** rather than teach `union_to_string_pattern` to compute a realistic penalty, it was deleted outright — the pre-existing `.ann` overload's delegating semantics (unwrap the union, recurse into the active value's own `to_string`) turned out to be the semantically-preferred behavior anyway (see `IMPLEMENTATION_NOTES.md`'s "`to_string` of a union" section), so there was nothing worth keeping the native pattern *for* once the shadowing was understood. `union_to_integer_pattern`/`union_get_pattern` are unaffected today (nothing else is registered on `to_integer`/`get` for a union-typed self to shadow), but carry the identical latent hazard.

**General lesson:** any native `functional::pattern` meant to coexist with (not unconditionally beat) other candidates on the same functional — including any `.ann`-declared overload that might later be added to the same name — must populate a realistic `match_penalty` itself. Leaving `penalty` untouched isn't "maximally generic" from the dispatcher's point of view; the comparator reads an empty `placeholders` vector as maximally *specific*, so an unpopulated penalty silently outranks a genuinely more-specific structural match instead of losing to it or tying with it.

## `do_rt_if_decl`'s branch-stash mechanism restored `scoped_locals_`/`scope_states_` after a `return`-terminated branch, but never `ns_`

**Files:** `src/annium/ast/fn_compiler_context.hpp`, `src/annium/ast/fn_compiler_context.cpp`

Found via `tests/test-suite/nested_declarations.ann`'s `make_tree`: a locally-declared `enum Tree`, referenced again after a no-`else` `if` whose only body ends in `return`, failed with `"Tree: undeclared identifier"` for code positioned *after* the `if`, in the same enclosing scope the `enum` itself was declared in.

**Root cause:** `fn_compiler_context::push_scope()`/`pop_scope()` keep `ns_` (the current namespace) and `scope_states_` in strict lockstep — each `push_scope()` appends exactly one `ns_` segment and one `scope_states_` entry; each `pop_scope()` removes exactly one of each. `declaration_visitor::do_rt_if_decl` (`ast/declaration_visitor.cpp`) pushes one scope for an `if`'s true-body, then must account for the possibility that the body's own `return`/`break`/`continue` already tore that scope down itself: `fn_compiler_context::append_return` calls `pop_all_scopes`, which unconditionally unwinds `scope_states_` (and, through `pop_scope`, `ns_`) all the way down to the *function's own root* (`while (scope_states_.size() > 1)`) — not just back to wherever this particular `if` started. `do_rt_if_decl` already compensates for `scoped_locals_`/`scope_states_` via a stash (`push_scopes_to_stash` before the branch, `peek_scopes_from_stash` after, if the branch terminated via `return`/`break`/`continue`) that snapshots and restores both — but the stash never captured or restored `ns_`. So after a `return`-terminated `if`-body with no `else` to otherwise re-establish it, `ns_` was left wherever `pop_all_scopes` had unwound it to (the function's absolute root), while `scope_states_` was correctly restored to a shallower, pre-`if` depth — the two invariant-linked quantities fell out of sync. Any name lookup after the `if` (`fn_compiler_context::lookup_functional`, purely `ns_`/`fregistry_`-based) then resolved against the wrong namespace.

**Fix:** `fn_compiler_context` gained a flat `ns_stash_` — a real saved copy of `ns_`'s parts, framed by a new `stash_state::ns_size` field — mirroring exactly the existing `scoped_locals_stash_`/`scope_states_stash_` pattern: `push_scopes_to_stash()` appends the current `ns_.parts()` onto it; `pop_scopes_from_stash()`/`peek_scopes_from_stash()` rebuild `ns_` from the saved tail slice (`ns_.truncate(0)` then `ns_.append(...)`) instead of trying to derive it from a remembered size alone. A size-only version (`ns_.truncate(so.ns_size)`) was tried first and is wrong: `truncate()` can only shrink, and if there was already outer nesting *before* the stashed branch, `pop_all_scopes` unwinds `ns_` all the way to the function's root — *below* that remembered size — leaving `truncate()` with no way to grow it back. Only a real saved copy of the parts themselves restores `ns_` correctly regardless of how much outer nesting existed before the branch.

**Test coverage:** `nested_declarations.ann`'s `make_tree` had originally been rewritten to an `if/else` (both branches ending in `return`, nothing after the `if`) as an immediate workaround while the root cause was still being traced; reverted back to its original no-`else` shape (the `if`'s `return`, followed by more code referencing `Tree` in the same enclosing scope) now that the actual bug is fixed, so the test exercises the real scenario again instead of avoiding it.

## A structural enum case with every field constexpr-valued crashed on field access, then failed to cast into its own union

**Files:** `src/annium/entities/struct/tuple_of_pattern.cpp`, `src/annium/entities/union/to_union_implicit_cast_pattern.cpp`

Found while adding `tests/test-suite/enums/enum_constexpr_cases.ann` — a structural enum case whose fields are *all* `name => expr` (constexpr-valued), e.g. `OK(text => "OK", value => 200)`. Grammar/semantics for constexpr struct fields already existed and were already exercised (mixed with runtime fields), but no structural case had ever had *zero* runtime fields before, which turns out to make the case's own struct value itself constexpr (`struct_init_pattern.cpp`'s existing `is_const_result = !argcount` logic — see `IMPLEMENTATION_NOTES.md`'s "All-constexpr structural enum cases" section for the full mechanism) — a code path that simply never ran before this test.

**Bug 1 — `tuple_of_pattern::apply` asserted a struct's own value is never constexpr.** `let ok: HttpStatusCode::OK = init();` (constexpr, per above) immediately crashed `BOOST_ASSERT(!arg_er.is_const_result)` the moment any field was read (`ok.text` → `bootstrap.ann`'s `get(self: @is_struct, ...) => get(self: tuple_of(self), ...)` → `tuple_of_pattern::apply`), since every struct value that had ever reached this relabel-to-underlying-tuple step before was a runtime value.

**Fix:** branch on `arg_er.is_const_result`. The existing runtime branch relabels the *type* (`arg_er.value_or_type = *res`, the tuple type id) because a runtime result's `value_or_type` names a type; a const result's `value_or_type` names the concrete *value* instead, so the new const branch mints the tuple type's own empty/unit value (`ctx.env().make_empty_entity(*res).id`) rather than reusing the type-swap. References are runtime-only by construction (`terms.hpp`), so a const self can never also be `tmd.is_ref` — asserted rather than handled.

**Bug 2 — `to_union_implicit_cast_pattern` assumed a constexpr self matching a union field's type by identity always needed real `implicit_cast` materialization.** With bug 1 fixed, `let s1: HttpStatusCode = ok;` still failed: `"cannot cast 'HttpStatusCode::OK' to 'union(HttpStatusCode::OK, ...)'"`. `try_match`'s type-matching branch set `exact_case = !er.is_const_result` unconditionally — correct for e.g. a constexpr numeric literal exactly matching a union field's type (its actual bytes still need pushing, so routing through `implicit_cast` is right), but wrong here: `HttpStatusCode::OK`'s underlying `implicit_cast(self) -> HttpStatusCode::OK` (an identity cast into its own exact type) simply didn't exist as a registered pattern for structs the way it does for tuples (`tuple_implicit_cast_pattern.cpp`'s own `src_type == exp.type` short-circuit), so the fallback cast search in `apply()`'s non-`exact_case` branch had nothing to find.

**Fix:** narrowed the `exact_case` decision specifically for this shape — a constexpr self whose *own type* is itself a struct is, by construction (bug 1's point again: only reachable by being all-constexpr), always zero runtime size, so matching a union field's type by identity needs no real materialization regardless of const-ness; `exact_case` is now `true` in that case too (`self_is_zero_size_struct = er.is_const_result && dynamic_cast<struct_entity const*>(&get_entity(env, er_type))`). `apply()`'s existing `exact_case && is_const_result` branch already pushed a dummy-null blob for a bare atom exactly matching a const field — its `BOOST_ASSERT(umd.which_field().is_const())` was dropped (no longer universally true: a constexpr struct here exactly matches a *non*-const, structural union field), and the same dummy-null push now covers both cases, correctly — a constexpr struct's runtime representation is exactly as empty as a bare atom's.

**Test coverage:** `enum_constexpr_cases.ann` (all-constexpr-fields cases in isolation) and `mixed_enum.ann` (a bare case, an all-constexpr structural case, and a runtime-field structural case together in one `enum`, including `match` over all three) both exercise this end to end — construction, field access, cast into the union, `to_integer`, and `match` (including field-destructuring arms).

## `numetron::integer`'s bigint `%` gave the wrong sign for two of the four dividend/divisor sign combinations

**File:** `modules/numetron/include/numetron/integer_view_arithmetic.hpp`

Surfaced by `tests/test-suite/arithmetic.ann`'s new `__modulo` coverage (added alongside Annium's new `%` operator): `18446744073709551615 % -7` (a `u64`/`i64` pair joining to arbitrary-precision `integer`) asserted `-1 != 1`. The new `modulo_numeric` (`entities/literals/numeric_promotion.cpp`) delegates to `numetron::integer`'s own `operator%` for the `integer` case, the same way `divide_numeric` already delegates to its `operator/` — and `operator%` ultimately calls `mod()` (this file), whose remainder-sign line was a byte-for-byte copy of `div()`'s quotient-sign line: `get<3>(result) = !(lsign + rsign) ? -1 : 1;`.

That formula is correct for a *quotient* (genuinely negative whenever the operands' signs differ, positive when they match) but wrong for a *truncating remainder*, which must carry the dividend's sign alone, independent of the divisor's sign (`l == q*r + rem` only holds with `rem`'s sign pinned to `l`'s). Concretely: `l=+7, r=-2` gives the correct quotient `q=-3` from that formula, but also computed `rem`'s sign the same way (signs differ → `-1`), producing `rem=-1` — failing `7 == (-3)*(-2) + (-1)` (`6 + -1 = 5 != 7`); the correct remainder is `+1` (`6 + 1 = 7`). The `l=+,r=+` and `l=-,r=+` cases happen to come out right by coincidence (the "signs differ" test and "what `lsign` alone would give" agree for 2 of the 4 combinations), which is how this stayed latent — the existing bigint-division tests in `arithmetic.ann` only ever exercised same-sign or positive-divisor operands.

**Fix:** `get<3>(result) = lsign;` — the remainder's sign is simply the dividend's own sign (`sgn()`, which is already `0` for a zero dividend), never a function of the divisor. `div()`'s quotient-sign line is untouched; it was never wrong.

## `to_fixed(f64_value, digits, mode)` crashed with `std::runtime_error("not implemented")` for essentially any float input

**File:** `src/annium/entities/literals/numeric_promotion.cpp`

Introduced by the `to_fixed`/`round` `rounding_mode` work: to make `to_fixed_string` honor an explicit `mode` for a float source (`std::to_chars`, used before that, has no rounding-mode parameter — it always follows whatever the current floating-point environment happens to be set to), its float branch was rewritten to get the source's *exact* decimal value via `exact_decimal_from_finite` and then round that down to `digits` fractional digits the same way `to_fixed_decimal_string` already rounds a genuine `decimal` source, in base 10.

That's exact, but `exact_decimal_from_finite` folds a float's binary exponent into a decimal one via `2^binexp == 5^-binexp / 10^binexp` — which keeps *binexp itself* as the resulting decimal's exponent. For a typical double `binexp` is around `-50`; for a subnormal one it's as low as `-1074`. Rounding that decimal down to a handful of digits needs a base-10 divisor of `10^n` for `n` up to ~1074 — around 3570 bits — which is far past `numetron::limb_arithmetic::udiv`'s single-64-bit-limb fast path (see `FUTURE_WORK.md`'s "Wire up ... `udiv`'s multi-limb divisor case"), so it threw `std::runtime_error("not implemented")`. This wasn't a contrived edge case: it reproduced for essentially any `to_fixed` call on an `f64`/`f32`/`f16` value with a normal, small `digits` count — including `formatBytes.ann`'s own `to_fixed(szval, digits, .half_up)`, `szval` being an `f64`.

**Fix:** added `to_fixed_string_from_finite` (anonymous namespace, `numeric_promotion.cpp`), which rounds a double to `digits` fractional digits directly from its `frexp`/`ldexp` binary representation, staying in base 2 the whole time, instead of ever materializing the exact base-10 decimal first. `value`'s bits are exactly `int_mantissa * 2^binexp`, so `value * 10^digits == int_mantissa * 5^digits * 2^(binexp + digits)`: when `binexp + digits >= 0` that's an exact multiply (no rounding possible at that scale); otherwise it's one division by `2^-(binexp + digits)`, whose required bit width tracks `binexp` directly (at most 1074) instead of `binexp`'s decimal-equivalent blowup (~3570 bits) — comfortably within `udiv`'s single-limb fast path for any normal-magnitude double and any typical `digits`, and it covers most subnormals too unless `digits` is unusually small relative to how tiny the value is. `to_fixed_string`'s float branch now calls this instead of `exact_decimal_from_finite` + `to_fixed_decimal_string`; the final "bigint magnitude + sign -> zero-padded string" formatting step was factored out of `to_fixed_decimal_string` into a shared `format_fixed_digits` helper so both paths produce identically-shaped output.

`exact_decimal_from_finite` itself is untouched and still used elsewhere (`can_convert_constexpr_value_safely`'s float-exactness checks) — it's the right tool for an *equality* check, just the wrong one for *rounding to a much shorter representation*, which is what forced this split. (Later moved into `numetron` itself as `exact_decimal(T)` — see `RESOLVED.md`'s "`decimal` vs. `f32`/`f64` comparisons used the wrong ... decimal conversion" entry.)

**Update:** the residual limitation originally noted here (an extreme subnormal double combined with a very small `digits` could still need a divisor wider than one limb) was eliminated, not just narrowed, when this code moved into `numetron` (`RESOLVED.md`'s "Moved `to_fixed_string`'s rounding algorithms into `numetron`" entry): the narrowing branch now divides by `2^k` via a right-shift (`>>`) with the exact remainder recovered by subtraction, instead of `sig / den`/`sig % den`. A bigint shift operates directly on limbs and never calls `udiv` at all, regardless of how large `k` is, so there's no longer any magnitude-dependent trigger surface for this function specifically.

## `basic_decimal_view<LimbT>::basic_decimal_view(float16)`'s exact-value computation silently overflowed `uint64_t`

**File:** `modules/numetron/include/numetron/decimal_view.hpp`

Found while giving float16's decimal constructor the same shortest/exact split f32/f64 already had (see `RESOLVED.md`'s "`decimal` vs. `f32`/`f64` comparisons used the wrong (shortest-round-trip, not exact) decimal conversion; float16 given a matching exact/shortest split" entry) — reviewing the existing exact-value algorithm's arithmetic before reusing it turned up a real overflow, not just an API-shape question.

The (then-active) exact computation folded a negative binary exponent into a decimal one via `sig *= pow5_table[neg_exp]`, `sig`/the table entries all `uint64_t`. For float16's smallest-normal-exponent bucket (`exp_bits == 1`) with a fully-odd mantissa (e.g. `mant_bits == 0x3FF`, giving `significand == 2047`, already odd, so no trailing-zero stripping reduces it), `neg_exp` reaches its maximum of 24, and `2047 * 5^24 == 2047 * 59,604,644,775,390,625 ≈ 1.22 × 10^20` — about 6.6× larger than `UINT64_MAX` (~1.84 × 10^19). The multiplication silently wrapped, producing a garbage significand for a real, reachable float16 bit pattern (not a contrived one — `exp_bits == 1` is simply float16's smallest normal magnitude, ~6.1 × 10⁻⁵).

**Fix:** the exact-value helper (`detail::exact_signed_decimal_from_float16`, same file) now accumulates in `basic_integer<LimbT>` (bigint) instead of `uint64_t` — a bigint has nowhere to overflow to. The float16 constructor no longer even needs this helper's full range to fit in one limb, since it now only computes the *exact* value as an internal scratch step while searching for the *shortest* round-tripping decimal (which is always small); the genuinely wide exact value is only ever returned from `numetron::exact_decimal(float16)` (`basic_decimal.hpp`), which returns an *owning* `basic_decimal` able to allocate however many limbs the result actually needs.

## `basic_decimal_view<LimbT>::basic_decimal_view(float16)`'s shortest-decimal search pushed a dangling `basic_integer_view` into a member that outlived it

**File:** `modules/numetron/include/numetron/decimal_view.hpp`

Caught by Valgrind (`Invalid read of size 8` inside `basic_integer_view::sgn()`, reached from `basic_decimal_view::operator basic_integer<...>()`) on the very next build after the overflow fix above — a second, unrelated bug in the same rewrite, this time a real memory-safety issue rather than a wrong-answer one.

The constructor's last step assigned `significand_ = (basic_integer_view<LimbT>)result_sig;`, where `result_sig` is a local `basic_integer<LimbT>`. `basic_integer::operator basic_integer_view<LimbT>()` (`basic_integer.hpp`) returns `aholder_.significand()`, which — even for a value small enough to live in the object's own inplace storage — wraps a `std::span` pointing directly at that storage (`inplace_limbs_`, a member array of `aholder_`) rather than copying it out. `result_sig` is a local variable that's destroyed when the constructor returns, so `significand_` (a member of `*this`, which outlives the constructor call) ended up holding a pointer into stack memory that had already been reused.

This pattern is safe when the view is consumed *within the same full expression* that creates the temporary — e.g. `try_divide_exact`/`divide_rounded`/`exact_decimal` (`basic_decimal.hpp`) all do `return result_t{ (view_t)result_sig, ... };`, where `basic_decimal`'s own constructor copies the view's bytes into its own storage synchronously, before `result_sig` goes out of scope. It's only unsafe when the view is *stored* somewhere that outlives the object it was cast from, which is exactly what assigning into a `basic_decimal_view`'s own member (rather than returning a fresh owning `basic_decimal`) does.

**Fix:** assign via a plain scalar instead: `significand_ = static_cast<int64_t>(result_sig);`, going through `basic_integer_view`'s own templated integral constructor, which copies the value's bytes into its *own* inplace storage — no reference to `result_sig` survives the statement. Safe here specifically because the shortest round-tripping decimal for a float16 is always a handful of digits, comfortably within a native `int64_t` — the exponent (`exponent_ = result_exp;`, always a plain `int64_t` already, never a bigint) never had this problem in the first place.

## `basic_decimal_view<LimbT>::basic_decimal_view(float16)`'s shortest-decimal search left one side of the interval unbounded at `float16::max()`/`float16::lowest()`

**File:** `modules/numetron/include/numetron/decimal_view.hpp`

Caught by CI (`basic_decimal_test.cpp`), not local testing — `to_string(decv_t{ (float16::max)() })` produced `"70000"` instead of `"65504"`, and the analogous `float16::lowest()` case produced `"-70000"` instead of `"-65504"`.

Root cause: the search loop bounds each shortened candidate against the midpoints to `value`'s two neighbors (`next_down()`/`next_up()`), via `bool lower_ok = !have_lo || ...` and `bool upper_ok = !have_hi || ...`. For the largest-magnitude finite float16 of either sign, the neighbor one step further from zero doesn't exist as a finite value — `next_up()` on `+max` (and `next_down()` on `-max`/`lowest`) overflows to infinity, so `have_hi`/`have_lo` is `false`. The `!have_hi ||`/`!have_lo ||` short-circuit was written to mean "no neighbor on this side, so nothing constrains it" — but that's wrong: a bound still exists, it's just not a *representable* one. `70000` and `65504` both parse back to `+infinity` under IEEE round-to-nearest (the correctly-rounded boundary sits at `65504 + 16 = 65520`, half an ULP above `65504`), so a candidate search with no upper bound at all will happily shorten straight past that boundary into a string that no longer round-trips to `value`.

**Fix:** when the real neighbor is missing, compute it *analytically* instead of leaving that side unconstrained: the boundary is exactly one ULP away from `value`, ULP-width computed directly from `value`'s exponent field (`detail::raw_binary_exponent_of_float16`) rather than from the (nonexistent) neighbor's own bit pattern. That extrapolated value is folded into a decimal `sig`/`exp` pair the same way every other neighbor is (`v_aligned +/- delta_aligned`), and `have_lo`/`have_hi` is then set back to `true`, so the rest of the loop needs no special-casing. `float16::max()`/`lowest()` were the only inputs that could ever hit this — every other finite float16 has a finite neighbor in both directions.

**Update:** with the bound fixed, this search's *correct* answer for `float16::max()`/`lowest()` turned out to be `"65500"`/`"-65500"`, not `"65504"`/`"-65504"` — a genuinely shorter decimal that still round-trips, because float16's neighbor spacing near its own extremes (32 either side) is coarse enough to fit one. That's mathematically right for "fewest digits that round-trip through float16's own resolution," but it also doesn't match what most other float16 tooling prints (they widen to double first, whose razor-thin resolution near the same value makes `"65504"` the only fewest-digit answer there). Rather than pick one silently, this became a `float16_decimal_mode` parameter on the constructor — see RESOLVED.md's "`basic_decimal_view<LimbT>::basic_decimal_view(float16)` gained a `float16_decimal_mode` parameter" entry.

## `obj.name = value` on a runtime `object` failed with "not a lvalue expression"

**File:** `src/annium/ast/base_expression_visitor.cpp` (`do_assign`)

When struct field referencing landed, `do_assign`'s 3-argument `set(self:, property:, value)` branch for `member_expression` was removed as dead code — the full suite confirmed no *struct* case reached it anymore. But it was also the only route to `bootstrap.ann`'s `::set(self: ~ runtime object, property: constexpr __identifier, $value: runtime)`: a runtime `object`'s property is not addressable (`::get` returns a fresh `any`), so `ref(obj.name)` fails and assignment ended at the bare `assign_error`. No suite test wrote an `object` property, so nothing caught it.

**Fix:** after `ref(lhs)` fails, a `member_expression` lhs dispatches `set(self: me.object, property: me.property, rhs)`; if that doesn't resolve either, the result is `assign_error` with the overload-resolution error appended as its cause. See `IMPLEMENTATION_NOTES.md`'s assignment section ("Non-addressable members use the type's property-set protocol").

**Second cause, same symptom:** with the branch restored, `obj.name = "test2"` still failed — `$value: runtime` rejected the constexpr `"test2"` with "expected: a runtime value". 85095e1 dropped `constraint_matcher`'s `argexp{ .modifier = to_value_modifier(pd.modifier()) }` initializer, so a pattern-constrained parameter (no type expression) always resolved its argument with the default `constexpr_or_runtime_value`, and a constexpr argument reached the pattern branch unmaterialized, where a runtime-only modifier rejects it. A type-constrained `runtime T` parameter was unaffected (`resolve_expression_expected_result` still requests `runtime_value`), which is why only the untyped form broke. **Fix** (`src/annium/functional/parameter_matcher.cpp`, `parameter_matcher::match`): a runtime-only pattern parameter (`can_be_only_runtime`, not `~ reference`, no expression constraint) now requests `runtime_value`, so `apply_cast` materializes the constexpr argument via `implicit_cast`; `has_been_casted` feeds the pattern branch's existing `casts` penalty, keeping a competing `constexpr` overload preferred for constexpr arguments.

## Linux link failure: `multiple definition of numetron::limb_arithmetic::detail::*_threshold_value`

**Files:** `CMakeLists.txt`, `projects/cmake/annium/CMakeLists.txt`, `projects/vs/annium/annium.vcxproj`, `projects/vs/tests/annium_tests.vcxproj`

numetron's multiplication thresholds (`toom/thresholds.hpp`) are declared `extern` when `NUMETRON_COMPILED` is defined (the definitions live in the library's `backend.cpp`) and defined `inline` in the header otherwise. The `numetron` CMake target exports `NUMETRON_COMPILED` (and `NUMETRON_BACKEND_ASM` when the library has the x86-64 assembly) as `PUBLIC` definitions, but the `annium` library only added numetron's include directory and never linked the target, so its translation units compiled the header-only configuration. `annium.cpp.o` thus carried inline (COMDAT) copies of the thresholds and `libnumetron.a(backend.cpp.o)` the strong definitions, and GNU ld rejected the pair. The MSVC projects had the same mismatch (no `NUMETRON_COMPILED` in `annium`/`annium_tests`, while `numetron.vcxproj` builds with it); the MSVC linker accepted it silently, leaving two independent sets of thresholds — an ODR violation.

**Fix:** `annium` now does `target_link_libraries(annium PUBLIC numetron)`, so it (and everything linking it) compiles with the library's exported configuration; numetron's `add_subdirectory` moved ahead of annium's. The VS projects define `NUMETRON_COMPILED;NUMETRON_BACKEND_ASM` for x64 (where `numetron.vcxproj` builds the MASM kernels) and `NUMETRON_COMPILED` for Win32.

**Rule:** any target that includes numetron headers and links the compiled `numetron` library must compile with the same `NUMETRON_COMPILED` / `NUMETRON_BACKEND_ASM` — in CMake, link the `numetron` target rather than just adding its include directory.

## A lambda with one runtime capture next to constant ones crashed when called ("unexpected array element type")

**File:** `src/annium/ast/base_expression_visitor.cpp` (the call of a functor)

A lambda's runtime captures are packed into an array only when there are at least two of them (`rt_capture_size > 1`,
the lambda's capture list); a constant capture lives in the functor's signature only. The call site unfolded the
captures whenever the functor's signature had more than two fields (`field_count() > 2`) — counting the constant
captures too. So `fn[name: runtime_cast("Alice"), suffix: "!"](...)` (one runtime capture, one constant) had its single
runtime value unfolded; `annium_unfold` takes a string for an array (a string blob is a char array) and threw. Hit by
hexform's `algorithms.ann`: a helper whose parameters were specialized by constant arguments captured them as constants
next to one runtime string.

**Fix:** the call site counts the non-constant capture fields and unfolds only when there are at least two of them.

**Test coverage added:** `tests/test-suite/captures.ann`.

## A `callable` variable called twice from a script crashed on the second call

**File:** `src/annium/library/annium_library.cpp` (`annium_invoke_callable`)

`annium_invoke_callable` *moved* the `shared_ptr<callable>` out of the stack slot of the callable, which can be the
variable itself (or the object a host property returns, shared with the host): the next call got a null callable —
an access violation. Calls of a script's handler by a host (`annium_callable::invoke` from C++) weren't affected.

**Fix:** the `shared_ptr` is copied.

**Test coverage added:** `tests/test-suite/captures.ann` (a callable variable called twice).

## `\uXXXX` in string literals was unusable, and the lexer accepted escapes the parser rejected

**Files:** `modules/sonia-prime/sonia/utility/parsers/utility.hpp` (`normilize_json_string_aux`), `src/annium/annium.l`

A literal's value is built by sonia-prime's `normilize_json_string`. It handled the four-hex-digit escape under the letter
`e` instead of `u`, so a JSON `A` (which sonia-prime's own JSON lexer accepts) threw "unexpected string character";
it also advanced the output iterator once more after `to_utf8` had already done so, and turned a surrogate pair into two
invalid 3-byte sequences. On the Annium side the lexer accepted `\x..`, `\0`/digits, `\a`, `\v` — all of which the
unescaper then rejected — and didn't accept `\u` or `\/` at all.

**Fix:** `normilize_json_string_aux` takes `\uXXXX`, combines a high + low surrogate pair into one code point (a lone
surrogate is an error) and leaves the iterator advance to `to_utf8`. The lexer's escape rules are now exactly the
unescaper's set: `\" \' \\ \/ \b \f \n \r \t \uXXXX`.

**Test coverage added:** `tests/test-suite/string_literals.ann`.

## `runtime_cast` of a constant whose implicit cast to the expected type folds crashed the compiler

**File:** `src/annium/functional/general/runtime_cast_pattern.cpp`

`let b: bool = runtime_cast("ab");` hit `BOOST_ASSERT(!ser.is_const_result)` in `runtime_cast_pattern::apply`.
`try_match` asks for its argument as a runtime value *of the expected type*; "ab" reaches `bool` through
`implicit_cast(~string) ~> bool` (`!empty($0)`), which folds to the constant `true` despite the runtime request, so a
constant reached `apply`. The same happened inside overload resolution: `f(runtime_cast("ab"))` with `f(runtime bool)`
among `f`'s overloads (found with `json::from`).

**Fix:** `apply` pushes such a constant as the runtime value (the code was there, commented out). And `try_match`, when
the argument folded through an implicit cast, takes it instead as a runtime value of its own type and leaves the cast to
the caller: there it counts as a cast in overload resolution, so `f(runtime_cast("ab"))` with `f(runtime string)` and
`f(runtime bool)` picks the string overload instead of an ambiguity (the cast inside `runtime_cast` was invisible to it).

**Test coverage added:** `tests/test-suite/casts.ann` (`runtime_cast("ab")` / `runtime_cast("")` as a bool),
`tests/test-suite/json.ann` (`json::from(runtime_cast(...))`).

## A source file starting with a UTF-8 byte order mark didn't parse

**File:** `src/annium/annium_parser.cpp` (`parser_context::parse`)

The lexer took the BOM (EF BB BF) as source text: an error at 1:1. Windows editors and PowerShell 5.1's
`Set-Content -Encoding utf8` write one. **Fix:** `parse` skips a leading BOM. **Test coverage added:**
`tests/test-suite/bom.ann`.

## `~tuple()` matched a one-element tuple instead of the empty one

**File:** `src/annium/annium.y` (`subpatterns`)

`tuple()` must be the empty tuple (the equivalent of void), so `~tuple()` must accept only the empty tuple. But a
`pattern-field` may be an unnamed field with an empty `pattern-field-sfx` (an empty `concept-expression-list-opt`): the
empty text between the parentheses parsed as one such field — any name, any value — so `~tuple()` meant `~tuple(_)`,
accepting exactly the one-element tuples and rejecting `()`. (Found when `json::from`'s walk over a struct's fields,
ending on `~tuple()`, dropped the last field.)

**Fix:** `subpatterns` turns that lone empty field into no fields. It is told apart from an explicit `_` by its name
placeholder having no location. The empty `pattern-field-sfx` stays: named fields such as `~array(of, size $size)` need
it.

**Test coverage added:** `tests/test-suite/tuple_operations.ann` (`~tuple()`, `~tuple(_)`, `~tuple(...)` against tuples
of zero, one and two fields).

## A one-element runtime array converted to another array type kept or gained the wrong shape

**File:** `src/annium/entities/array/array_implicit_cast_pattern.cpp`

A runtime fixed-size array of one element is its bare element at runtime: `fixed_array_make_pattern` skips `arrayify`
for one element and `fixed_array_get_pattern` reads it as is. An unsized array (`[T]`) is always a real array. The
cast between array types ignored this in both directions:

- with the same element type it only relabeled the value, so `[x,]` became a `[T]` that was still the bare element:
  `let a: [integer] = [runtime_cast(1),]; size(a)` failed with `expected array, got 1`, and for `[string]` (also
  `runtime_cast(["x",])`, or such an argument to a `[string]` parameter) the process died;
- with an element cast it always ran `arrayify`, so `let b: decimal[1] = [runtime_cast(1),]` held a one-element array
  where its type promised the bare element (`b[0]` gave `[1:decimal]`).

**Fix:** the match descriptor keeps the result's size; the same-element-type path wraps a one-element fixed array into
`arrayify(1)` when the result is unsized, and the element-cast paths (runtime and constant argument) call `arrayify`
unless the result is a one-element fixed-size array (`needs_arrayify`).

**Test coverage added:** `tests/test-suite/array_operations.ann` (one-element arrays converted to `[integer]`,
`[decimal]`, `decimal[1]`, `[string]`, and passed to a `[string]` parameter).

## A string given to an array builtin terminated the process instead of raising an error

**File:** `src/annium/library/annium_library.cpp`

Reached through the one-element `[string]` cast above (a bare string handed to `__array_size`), and directly by
`__array_size(runtime_cast("x"))`.

**Cause:** the array builtins (`__array_size`, `__array_at`, `__array_set_at`, `__ref_at`) dispatch on the blob through
`blob_type_selector` and treat the type it passes as the array's *element* type: their generic branch calls
`array_size_of<T>`/`data_of<T>` with it. But `blob_type_selector` passes an element type only for a packed scalar array
or a boxed one (`blob_result`); for a string (and an error) it passes `std::string_view`, for an object
`sonia::invocation::object` — the type of the whole value. Those blobs pass the builtins' `is_array` check, since
`blob_type::string`/`error`/`object` carry blob_type's "is array" bit (a string is stored as an array of characters). So a
string's bytes were read as an array of `string_view`s: a 32-byte string had "size" 2, and `__array_at` would have built
a `string_view` from the string's characters taken as a pointer. The guards excluded only `nullptr_t`/`void` (and
`object` in two of the four).

How it ended the process rather than raising: `array_size_of<T>` asserts that the byte size is a multiple of
`sizeof(T)`, false for most strings read as `string_view`s. In this build `BOOST_ASSERT` stays on in release
(`BOOST_ENABLE_ASSERT_HANDLER`, `sonia/config.hpp`) and its handler throws, but `array_size_of` is declared
`noexcept(!sonia_is_debug)` — `noexcept` in release — so the throw called `std::terminate` (`0xC0000409`). That
combination (a release-active, throwing assert inside a release-`noexcept` function) is left as it is in `sonia-prime`;
it only turned the wrong instantiation into a crash.

**Fix:** the four builtins take the element type from an explicit list, `is_array_element_v` (integral, floating point,
`float16`, `blob_result` — the same set `__unfold` already accepted), and raise `expected array, got ...` for anything else,
so `array_size_of`/`data_of` are never instantiated with a whole-value type. `__unfold` checks `is_value_array` (`is_array`
and not a string): to it a string is one value, left alone like any other non-array.

**Test coverage:** none automated — the suite (`tests/annium_test.cpp`) compares a program's output and has no way to
expect a runtime error; checked by hand (`__array_size` on strings of 1, 32 and 42 bytes: an error each, no termination).

## A changed `bootstrap.ann` reached the CMake + Ninja + MSVC build one build late

**Files:** `projects/cmake/annium/CMakeLists.txt`, `projects/vs/annium/annium.vcxproj`, `src/annium/generate_bootstrap.ps1`

Both builds wrote the generated header (then `bootstrap_code.generated.hpp`) into `src/annium/`, outside the build
directory. With Ninja and MSVC the header had two ninja nodes: CMake names the custom command's output by its absolute
path, while the `/showIncludes` dependency of `annium.cpp.obj` is stored relative to the build directory. The objects
got only an order-only edge from `target_sources`, so the run that regenerated the header did not recompile
`annium.cpp`: the built `anniumc` embedded the previous bootstrap until the next build. Besides, the MSBuild and
CMake builds of one working tree wrote the same file.

**Fix:** the header, now `annium_bootstrap.generated.hpp`, is generated into the build directory like the parser:
`<binary dir>/generated/` in CMake, `$(IntDir)generated\` (`AnniumGeneratedDir`) in `annium.vcxproj`, with that directory
on `annium.cpp`'s include path. Inside the build directory both names of the node agree. The new name keeps a stale
`src/annium/bootstrap_code.generated.hpp` of an older working tree (git-ignored, so never removed by git) from shadowing
the generated header, since `#include "..."` searches the includer's directory first.

## The library didn't compile with clang on Linux: `nullptr_t` without `std::`

**Files:** `src/annium/ast_terms.hpp`, `src/annium/errors.hpp`, `src/annium/errors/utility.hpp`,
`src/annium/ast/expression_visitor.hpp`, `src/annium/functional/basic_fn_pattern.hpp`, `src/annium/functional/basic_fn_pattern.cpp`,
`src/annium/functional/functional.hpp`, `src/annium/functional/pattern_matcher.cpp`, `src/annium/annium_environment.cpp`

These files named `nullptr_t` unqualified. GCC's libstdc++ headers, MSVC's STL and libc++ happen to put it in the global
namespace too, so GCC, MSVC and the Apple and Android builds accepted it; clang with libstdc++ on Linux does not
(`unknown type name 'nullptr_t'`). Found by the `linux/clang` build of the otok recipe.

**Fix:** `std::nullptr_t` everywhere. sonia-prime's headers (`sonia/utility/functional/hash.hpp`, `invocation.hpp`,
`event_emitter.hpp`) had the same and are fixed in sonia-prime; numetron's `config/cmath.hpp` defined its GCC 13
`std::logl`/`std::powl` shim for clang too (clang defines `__GNUC__` as 4), and is fixed in numetron.

## A copied expression with branches still pointed to the branches of its source

**File:** `src/annium/annium_semantic.cpp` (`managed_expression_result`, `retrieve_indirect`)

`make_indirect_value` stores the code of an expression, and `retrieve_indirect` hands out copies of it. The copy was made
entry by entry: a copied `conditional_t`/`switch_t`/`loop_scope_t` kept the `expression_span`s of its branches, which are
the entries of the source, although the branches themselves were copied too (`branches_expressions`). When the source was
destroyed, its entries went back to the pool of the environment, and the copy executed whatever was put there next.
Found by reading, before lowering `&&`/`||` to conditionals made such expressions common.

**Fix:** `expression_copier` remembers the copy of each entry and then turns the branch spans of the copied statements to
the copies. Besides, `base_expression_visitor::apply_cast` of a constant result dropped its `branches_expressions` while
keeping the `expressions` that point to them; it keeps both now.

## Patterns dropped the branches and the temporaries of their arguments

**Files:** `string_concat_pattern.cpp`, `tuple_equal_pattern.cpp`, `tuple_implicit_cast_pattern.cpp`, `deref_pattern.cpp`,
`equal_pattern.cpp`, `error_pattern.cpp`, `functional.cpp` (`match::apply`), `prepared_call.cpp` (`expr ...` of a tuple)

These took only `expressions` of an argument (some also `temporaries`) into their own result. The entries of the lost
`branches_expressions` went back to the pool, so the code of a branch was replaced with something unrelated ("wrong stack
index", an access violation); a lost temporary ended as "resolve_variable_index (N) variable not found". For example,
`to_string((a, i) == (b, i)) .. "\n"` failed so before `&&`/`||` became conditionals, which only made it common.

**Fix:** they pass on all three parts. To append the code of an argument, use `append_semantic_result`; where the order
requires a manual `concat`, carry `branches_expressions` and `temporaries` as well. Regression tests: `short_circuit.ann`.

`syntax_expression_result::is_const_result` had no initializer either, and `functional::find` moved an uninitialized one
(harmless, reported by UBSan); it is `false` by default now.

## Printing an entity whose signature has no result read an empty `optional`

**File:** `src/annium/annium_semantic.cpp` (`signatured_entity::print_to`)

`print_to` compared `sgn.result->entity_id()` with `typename` without checking that there is a result. The entity of
`typename` itself has none (it is the type of types), and it is the first one the environment creates. A debug build
prints each new entity for its `debug_name`, so with the assertions of libstdc++ (on by default without optimization)
it aborted in the constructor of `environment`, before any script. In other builds it was a silent undefined behavior.

**Fix:** `sgn.result` is checked first, as `environment::print_to(entity_signature)` does.

## `&` and `|` of a negative `integer` were wrong

**File:** numetron's `include/numetron/integer_view_arithmetic.hpp` (`binand`, `binor`, `binxor`, `binnot`, `shift_right`)

numetron keeps an integer as a sign and a magnitude. The bitwise functions combined the magnitudes and gave the result the
product of the signs, so `-1 & 255` was -1 (255 for the fixed-width types), `-6 | 3` was -7 instead of -5. `shift_right`
shifted the magnitude, rounding towards zero: `-1 >> 1` was 0; it also truncated a 64-bit count to 32 bits. `binnot`
inverted the limbs of the magnitude, and returned no limbs for 0. `&` and `|` of `integer` had only been tested on
non-negative values.

**Fix (numetron):** with a negative operand the functions work on the two's complement, extended without end;
`shift_right` rounds down. Tested against GMP (`tests/bitwise_test.cpp`); annium's cases are in `shifts.ann`.

## A loop at the very start of a function made one turn

**File:** `src/annium/vm/vmasm_builder.hpp` (`function_builder::materialize`)

`fn f() -> () { while countdown(5) { print("."); } }` printed one dot. A label before the first instruction of a function
has a null instruction, and `materialize` took a jump with a null operand for a block without a jump, so it left out the
jump back to the start of the loop. A function with parameters or variables has a prologue there, so only a function whose
code begins with a loop was affected. An image built before the fix has to be built again.

**Fix:** a block has a jump if its operation says so, and the null label is the first block. Test: `first_loop.ann`.

## A function of `while true {}` was taken for an empty one

**File:** `src/annium/ast/fn_compiler_context.cpp` (`procedures_lookup_visitor`)

`fn f() -> () { while true {} }` has no calls and no assignments, so it was "empty", and its calls were left out: `f();`
returned. (With the bug above, the function would have returned as well.)

**Fix:** a loop that takes a next turn makes the function not empty. Test: `annium_load_limits_test`.

## A decimal literal as a floating type was wrong or didn't compile

**Files:** numetron's `limbs_from_decimal_string.hpp`, `basic_decimal.hpp`, `decimal_view.hpp`;
`src/annium/entities/literals/numeric_literal_implicit_cast_pattern.cpp`, `numeric_literal_div_pattern.cpp`,
`numeric_literal_mod_pattern.cpp`, `numeric_promotion.hpp`/`.cpp`

`let r: f64 = 100.0;` gave 1, `let r: f64 = 0.0001;` didn't compile, and `x / 100.0` was the internal error
"unsupported literal type". Several causes:

- The parser of decimals lost the zeros between the last significant digit and the point: `100.0` was 1, `250.0` was 25.
  Every `decimal` was affected, not only those cast to `f64`.
- A decimal whose exponent isn't stored inplace (beyond +-127: `1e300`) lost its significand when it was parsed (`1e300`
  was 0) and got the control bits of the inplace form into it by arithmetic (`1e300 * 1.0`).
- The conversion of a decimal to `double` lost bits below about 1e-292 (to `float`, below about 1e-31): the exponent of
  the mantissa's lowest bit was limited by that of the smallest normal value, not of the smallest subnormal one.
- The implicit cast of a constant to a floating type required an exact value, which 0.0001 doesn't have.
- `/` and `%` of a run-time value and a literal had no case for a `decimal` literal.
- The check of a decimal constant against an integer type looked at the significand alone, so 1000.0 (`1e3`) passed as `u8`.

**Fix:** the first three in numetron; the cast rounds to the nearest value and rejects only what is out of range; `/` and
`%` take decimal literals; the integer check takes the whole value. Tests: `decimal_literals.ann`, `annium_error_test`,
numetron's `basic_decimal_parse_test`.

## Safe implicit casts of run-time numbers were an internal error

**Files:** `src/annium/entities/literals/numeric_literal_implicit_cast_pattern.cpp`, `numeric_promotion.hpp`/`.cpp`

`let r: i64 = n;`, `let r: f64 = n;` (`n: i32`) or `let r: decimal = x;` (`x: f64`) matched the cast and then stopped with
"runtime conversion is not implemented": only the casts to `integer`, and of integers to `decimal`, had code.

**Fix:** `__convert_numeric` for the other pairs. Test: `numeric_types.ann`.

## A constant of a floating type couldn't be cast to any other type

**File:** `src/annium/entities/literals/numeric_promotion.hpp` (`can_convert_constexpr_value_safely`)

`let a: f64 = 2.0; let b: decimal = a;` was "cannot be converted without loss of precision", and `n + a` with a run-time
`n: i32` an internal error: the check had no case for a floating source.

**Fix:** such a constant is cast to whatever a run-time value of its type is, and to a narrower type if that holds the
value exactly. Since it now matches the overloads of several numeric types, `match_penalty::numeric_conversions` prefers
the one of its own type; the same call with an `i32` constant and the overloads `i32` and `i64` was ambiguous. Test:
`numeric_types.ann`.

## A floating constant as a `decimal` kept only 6 digits

**File:** `src/annium/entities/literals/numeric_promotion.hpp` (`floating_point_to_numeric`)

0.1234567890123 would become 0.123457: the conversion went through a stream with its default precision. It was hidden by
the previous one.

**Fix:** the shortest decimal of the value, as at run time. Test: `numeric_types.ann`.

## A division of a run-time integer by a decimal constant was an integer one

**Files:** `src/annium/entities/literals/numeric_literal_div_pattern.cpp` and the other arithmetic patterns

`n / 2.0` was 3 for `n = 7` (0.1.4): the constant took the type of `n`, since its value fits it.

**Fix:** only an integer constant adapts to the other operand; a `decimal` one keeps its type, and the division is the
compile error it is for `n / 0.1`. Tests: `annium_error_test`, `numeric_types.ann`.
