//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include <cmath>
#include <iostream>
#include <optional>
#include <sstream>

#include "annium/environment.hpp"
#include "sonia/utility/invocation/invocation.hpp"

namespace annium {

// True for the 13 concrete arithmetic numeric types (fixed-width integers, floating types,
// and the arbitrary-precision integer/decimal types). Excludes bool: it participates in
// numeric literal casts but is not itself an arithmetic operand.
bool is_numeric_eid(builtin_eid type) noexcept;

// True for the 9 integral-kind types (fixed-width integers and the arbitrary-precision integer
// type) among is_numeric_eid's 13 -- excludes decimal and the floating types, and (like
// is_numeric_eid) excludes bool. Bitwise & and | are only defined for these: see
// numeric_literal_bit_and_pattern/numeric_literal_bit_or_pattern, which use this to reject a
// float/decimal operand before ever reaching bit_and_numeric/bit_or_numeric below (bool's own
// & and | go through the separate bool_bit_and_pattern/bool_bit_or_pattern instead, since bool
// isn't itself numeric).
bool is_integral_kind_eid(builtin_eid type) noexcept;

// Is a runtime value of `source_type` always representable as `target_type` without any
// possibility of precision loss, independent of the actual value? This is the directed
// safe-conversion graph implicit casts rely on; strongest_numeric_type() takes its join.
bool is_always_safe_runtime_conversion(builtin_eid source_type, builtin_eid target_type);

// The result type of combining two numeric operands of types `a` and `b` in an arithmetic
// expression: the smallest numeric type both `a` and `b` safely convert into (the join over
// is_always_safe_runtime_conversion). Same-family operands pick the wider/dominant type
// (i8+i32 -> i32); incomparable operands (signed/unsigned collisions, mixed int/float, integer
// vs decimal) escalate to the smallest common safe supertype (i32+u32 -> i64, i64+u64 ->
// integer, i32+f32 -> f64, integer+decimal -> decimal).
//
// Combining two integral-kind types never picks a floating-kind result purely because some
// small enough candidate happens to also fit a narrow float exactly -- e.g. i8+u8 could safely
// reach both i16 and f16, but the intended (and only integral) result is i16.
builtin_eid strongest_numeric_type(builtin_eid a, builtin_eid b);

// Maps a VM runtime blob's concrete storage type to the corresponding numeric builtin_eid, so
// runtime code (which only sees blob_type) can drive strongest_numeric_type() the same way the
// compiler does. Dereferences blob_reference first.
builtin_eid numeric_builtin_eid_of(blob_result const& b);

// Adds two numeric operands, both read out as the C++ representation of `result_type` (which
// must be the strongest_numeric_type() of the operands' own types, or at least a type both
// safely convert into), and returns the sum as a blob of `result_type`. Shared by the runtime
// __plus_numeric extern and the constexpr fold in numeric_literal_plus_pattern -- smart_blob
// exposes the same generic as<T>() accessor for VM stack values and constexpr literal values.
smart_blob add_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as add_numeric, but lhs - rhs. Operand order matters here (unlike addition), so
// callers must keep lhs/rhs in their original left/right position.
smart_blob subtract_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as add_numeric, but lhs * rhs.
smart_blob multiply_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as add_numeric, but lhs / rhs. `result_type` is never builtin_eid::decimal --
// numeric_literal_div_pattern rejects decimal operands before this is ever called (division isn't
// defined for decimal yet, pending a design decision -- see FUTURE_WORK.md). Two integral-kind
// operands truncate (C++ integer division semantics), matching the caller's join rule of picking
// an integral result_type only when both operands are integral-kind.
smart_blob divide_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as add_numeric, but lhs % rhs. `result_type` is never builtin_eid::decimal --
// numeric_literal_mod_pattern rejects decimal operands before this is ever called (unlike
// divide_numeric, there's no constexpr escape hatch either -- decimal modulo has no design yet,
// see FUTURE_WORK.md). Two integral-kind operands use native C++ `%` (remainder, sign follows the
// dividend, matching divide_numeric's truncating-toward-zero `/`); floating-kind operands use
// std::fmod, which follows the same toward-zero-truncation convention.
smart_blob modulo_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as add_numeric, but lhs & rhs. `result_type` must be one of the 9 integral-kind
// types (see is_integral_kind_eid) -- numeric_literal_bit_and_pattern rejects any other type
// (decimal, f16/f32/f64) before this is ever called, same reasoning as divide_numeric excluding
// decimal.
smart_blob bit_and_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as bit_and_numeric, but lhs | rhs.
smart_blob bit_or_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

// Same shape as bit_and_numeric, but lhs ^ rhs.
smart_blob bit_xor_numeric(smart_blob const& lhs, smart_blob const& rhs, builtin_eid result_type);

enum class shift_direction : uint8_t { left, right };

// `integer << count` loses nothing, so its count is limited: it can come from a hostile file, and the result takes
// count / 8 bytes. (`>>` and the shifts of the fixed-width types take a count of any size.)
inline constexpr uint32_t max_integer_left_shift = 1u << 20;

// Why a value of the type `value_type` can't be shifted by `count`, or an empty string if it can.
string_view shift_count_error(numetron::integer_view count, builtin_eid value_type, shift_direction dir) noexcept;

// value << count or value >> count. Unlike the operations above the operands aren't joined: the result has the type of
// the value (`value_type`, an integral one), `count` is of any integral type and must have passed shift_count_error.
// `<<` on a fixed-width type drops the bits that don't fit. `>>` rounds down: it is arithmetic for the signed types and
// `integer`, logical for the unsigned ones. A count of the width or more gives what shifting bit by bit would.
smart_blob shift_numeric(smart_blob const& value, numetron::integer_view count, builtin_eid value_type, shift_direction dir);

// Attempts an exact constexpr `decimal / decimal` division. Unlike +, -, * (see divide_numeric's
// comment), decimal division has no general definition here: most quotients (e.g. 1/3) don't have
// a finite base-10 representation. Thin wrapper around numetron::try_divide_exact (basic_decimal.hpp)
// -- the actual gcd/factor-out-2s-and-5s algorithm lives there now, pure bigint arithmetic with no
// Annium dependency (same move as to_fixed_string's own, see RESOLVED.md's "Moved to_fixed_string's
// rounding algorithms into numetron" and "...divide_decimal_rounded/try_divide_decimal_constexpr..."
// entries). Returns std::nullopt for division by zero or a non-terminating (repeating) quotient;
// numeric_literal_div_pattern turns either into a compile error. constexpr-only by design: at
// runtime nothing could reject a non-terminating result until the actual operand values are known,
// so the plain `/` operator stays fully undefined for decimal at runtime -- see FUTURE_WORK.md.
// (The explicit `divide(a, b, scale, mode)` bootstrap.ann function, see
// numetron::decimal_round_mode/divide_decimal_rounded below, is the runtime-safe alternative: it
// always produces a result by rounding to a caller-chosen scale instead of rejecting anything.)
std::optional<numetron::decimal> try_divide_decimal_constexpr(numetron::decimal_view lhs, numetron::decimal_view rhs);

// Divides two decimal values, rounded to at most `scale` digits after the decimal point. Unlike
// try_divide_decimal_constexpr, this never rejects a non-terminating quotient -- it always produces
// a result, by rounding. Thin wrapper around numetron::divide_rounded (basic_decimal.hpp) -- the
// actual significand/exponent scaling and remainder tie-break live there now (same move as
// try_divide_decimal_constexpr's own, see RESOLVED.md). This wrapper's own job is just guarding
// unimplemented modes with Annium's own THROW_NOT_IMPLEMENTED_ERROR (rather than letting numetron's
// plain std::runtime_error escape, which wouldn't match this codebase's own "not implemented yet"
// exception type) -- only decimal_round_mode::half_even is implemented so far, every other mode
// throws, see FUTURE_WORK.md. Returns std::nullopt for division by zero (the caller,
// annium_divide_decimal_rounded, turns that into a runtime exception).
//
// `mode` is `numetron::decimal_round_mode` (decimal_view.hpp) directly -- Annium keeps no separate
// mirror enum of its own (see divide_decimal_rounded's git history / RESOLVED.md for why one was
// tried and then dropped). bootstrap.ann's own `rounding_mode` enum still has to mirror it
// member-for-member (ordinal order must match exactly -- the bootstrap.ann `divide(...)` wrapper
// crosses the runtime boundary by passing `to_integer(mode)`'s bare ordinal to
// __divide_decimal_rounded, there's no shared symbolic type across that boundary).
std::optional<numetron::decimal> divide_decimal_rounded(numetron::decimal_view lhs, numetron::decimal_view rhs, uint32_t scale, numetron::decimal_round_mode mode);

// Formats `d` to exactly `digits` fractional digits (zero-padded, never trimmed), correctly rounded.
// `digits` must be >= 0 (annium_numeric_to_fixed, the only caller, already clamps). Thin wrapper
// around numetron::to_fixed_string(numetron::decimal_view, digits, numetron::decimal_round_mode)
// (decimal_view.hpp) -- the actual bigint significand/exponent rounding algorithm lives there now,
// since it's pure numetron arithmetic with no Annium dependency (see RESOLVED.md's "Moved
// to_fixed_string's rounding algorithms into numetron" entry). This wrapper's own job is just
// guarding unimplemented modes with Annium's own THROW_NOT_IMPLEMENTED_ERROR (rather than letting
// numetron's plain std::runtime_error escape, which wouldn't match this codebase's own "not
// implemented yet" exception type) -- only decimal_round_mode::half_even and ::half_up are
// implemented (mirroring the two conventions round(value, digits, mode) implements natively in
// annium_library.cpp), every other mode throws.
std::string to_fixed_decimal_string(numetron::decimal_view d, int64_t digits, numetron::decimal_round_mode mode);

// Formats any numeric value to exactly `digits` fractional digits (zero-padded, correctly rounded,
// per `mode` -- backs bootstrap.ann's to_fixed(value, digits, mode)). Always exact, but splits into
// two different rounding paths by source kind, both now living in numetron (decimal_view.hpp) --
// this function is just the builtin_eid dispatch:
//
// - A `decimal` source, or any integral source (fixed-width int, bigint integer), is already exact
//   when read as a numetron::decimal_view (no Dragonbox involved for those -- see
//   sonia::invocation::from_blob<basic_decimal_view<LimbT>>, invocation.hpp) -- rounded directly via
//   to_fixed_decimal_string above (itself calling numetron::to_fixed_string's decimal_view overload).
// - An f16/f32/f64 source is read as a double first (exact: decimal_view -> double round-trips
//   losslessly by Dragonbox's own round-trip guarantee) and then rounded by
//   numetron::to_fixed_string's floating-point overload, which stays in base 2 throughout rather
//   than going through an exact base-10 decimal -- see that overload's own comment (decimal_view.hpp)
//   for why the base-10 route needs a divisor far too wide for numetron::limb_arithmetic::udiv's
//   single-limb fast path for essentially any real float input, not a contrived one (see
//   BUGFIXES.md), while the base-2 route uses only shifts and subtraction (no division at all,
//   hence no udiv-width concern regardless of magnitude).
//
// (An even earlier version went through `double` + std::to_chars(..., chars_format::fixed) instead
// of either exact path -- that couldn't have honored `mode` at all for a float source, since
// std::to_chars has no rounding-mode parameter, it always uses whatever the current floating-point
// environment's rounding mode happens to be -- which is *why* `mode` forced a rewrite in the first
// place, rather than just being bolted on.)
std::string to_fixed_string(smart_blob const& value, int64_t digits, numetron::decimal_round_mode mode);

// Can the constexpr value `source_val` (of type `source_type`) be represented in `target_type`
// without loss of precision? Used to check, at compile time, whether a literal operand's
// actual value fits a candidate result type.
template<typename SourceValue>
bool can_convert_constexpr_value_safely(SourceValue const& source_val, builtin_eid source_type, builtin_eid target_type)
{
    if (source_type == target_type) return true;

    if constexpr (std::is_same_v<SourceValue, bool>) {
        // bool can be converted to any numeric type
        return true;
    } else if constexpr (std::is_same_v<SourceValue, numetron::integer_view>) {
        // Check if integer value fits in target type
        switch (target_type) {
            case builtin_eid::i8:
                return source_val.template is_fit<int8_t>();
            case builtin_eid::u8:
                return source_val.template is_fit<uint8_t>() && source_val.sgn() >= 0;
            case builtin_eid::i16:
                return source_val.template is_fit<int16_t>();
            case builtin_eid::u16:
                return source_val.template is_fit<uint16_t>() && source_val.sgn() >= 0;
            case builtin_eid::i32:
                return source_val.template is_fit<int32_t>();
            case builtin_eid::u32:
                return source_val.template is_fit<uint32_t>() && source_val.sgn() >= 0;
            case builtin_eid::i64:
                return source_val.template is_fit<int64_t>();
            case builtin_eid::u64:
                return source_val.template is_fit<uint64_t>() && source_val.sgn() >= 0;
            case builtin_eid::f16:
                // Exact comparison against the (possibly rounded) float16 value -- correctly
                // rejects a bigint/fixed-width value too large for float16 to represent exactly
                // (e.g. 2^63+1 rounding to 2^63), same class of issue as draft.ann's commented-out
                // f_pow2/big_pow2_plus1 case at the top of the file. numetron::operator==(basic_
                // integer_view, floating_point) already handles non-finite/fractional rhs safely
                // (returns false rather than throwing), so no separate isfinite guard is needed here.
                return source_val == static_cast<float>(numetron::float16_cast(source_val));
            case builtin_eid::f32:
                return source_val == static_cast<float>(source_val);
            case builtin_eid::f64:
                return source_val == static_cast<double_t>(source_val);
            case builtin_eid::integer:
            case builtin_eid::decimal:
                return true; // arbitrary precision: any integer/bigint value fits exactly
            default:
                return false;
        }
    } else if constexpr (std::is_same_v<SourceValue, numetron::decimal_view>) {
        // Check if decimal value can be converted
        switch (target_type) {
            case builtin_eid::i8:
            case builtin_eid::u8:
            case builtin_eid::i16:
            case builtin_eid::u16:
            case builtin_eid::i32:
            case builtin_eid::u32:
            case builtin_eid::i64:
            case builtin_eid::u64: {
                if (!source_val.significand()) return true;
                if (source_val.exponent().sgn() < 0) return false; // has fractional part
                if (source_val.exponent() > 19) return false; // above 2^64; the value itself can be huge
                numetron::integer ival = static_cast<numetron::integer>(source_val); // the significand alone isn't the value: 1000.0 is 1e3
                return can_convert_constexpr_value_safely(static_cast<numetron::integer_view>(ival), builtin_eid::integer, target_type);
            }
            case builtin_eid::integer:
                if (source_val.exponent().sgn() < 0) return false; // has fractional part
                return true; // arbitrary precision: any integral decimal value fits
            case builtin_eid::f16: {
                // Round-trip through float16 and back: if converting loses any digit of the
                // original (normalized) significand/exponent, float16_cast()'s rounding would
                // have discarded precision -- not "always safe" the way an exact-family
                // conversion is. A magnitude that overflows float16's range entirely (-> +-inf)
                // is rejected up front, since numetron::exact_decimal throws for a non-finite
                // value rather than reporting "doesn't fit".
                numetron::float16 f16v = numetron::float16_cast(source_val);
                if (!f16v.is_finit()) return false;
                return numetron::exact_decimal(f16v) == source_val;
            }
            case builtin_eid::f32: {
                float f32v = static_cast<float>(source_val);
                if (!std::isfinite(f32v)) return false;
                return numetron::exact_decimal(f32v) == source_val;
            }
            case builtin_eid::f64: {
                double_t f64v = static_cast<double_t>(source_val);
                if (!std::isfinite(f64v)) return false;
                return numetron::exact_decimal(f64v) == source_val;
            }
            case builtin_eid::decimal:
                return true; // same type; source_type == target_type already returned true above
            default:
                return false;
        }
    } else {
        // f16, f32, f64: whatever a runtime value can be cast to, and a narrower type if it holds this very value
        if (is_always_safe_runtime_conversion(source_type, target_type)) {
            return target_type != builtin_eid::decimal || std::isfinite(static_cast<double_t>(source_val));
        }
        double_t value = static_cast<double_t>(source_val);
        switch (target_type) {
        case builtin_eid::f16:
            return !std::isfinite(value) || static_cast<double_t>(static_cast<float>(numetron::float16_cast(value))) == value;
        case builtin_eid::f32:
            return !std::isfinite(value) || static_cast<double_t>(static_cast<float>(value)) == value;
        case builtin_eid::f64:
        case builtin_eid::decimal:
            return false; // safe for any source, see above
        default: {
            // the integers up to 2^63, NaN isn't one of them
            if (!(std::abs(value) < 9223372036854775808.0) || std::trunc(value) != value) return false;
            numetron::integer ival{ static_cast<int64_t>(value) };
            return can_convert_constexpr_value_safely(static_cast<numetron::integer_view>(ival), builtin_eid::integer, target_type);
        }
        }
    }
}

// Finds the smallest numeric type T such that `runtime_type` safely converts into T (or T is
// `runtime_type` itself) and the constexpr `literal_value` (of type `literal_type`) fits T
// without loss of precision. Used when combining a runtime operand with a literal operand: the
// literal adapts to (at most) a minimal widening of the runtime operand's own type, instead of
// forcing promotion to the literal's own default type (bare integer literals default to
// `integer`, which would otherwise make every runtime-plus-literal expression allocate a bigint).
template <typename LiteralValue>
builtin_eid widen_for_literal_fit(builtin_eid runtime_type, LiteralValue const& literal_value, builtin_eid literal_type)
{
    if (can_convert_constexpr_value_safely(literal_value, literal_type, runtime_type)) return runtime_type;

    constexpr builtin_eid all_numeric_eids[] = {
        builtin_eid::i8, builtin_eid::u8, builtin_eid::i16, builtin_eid::u16,
        builtin_eid::i32, builtin_eid::u32, builtin_eid::i64, builtin_eid::u64,
        builtin_eid::f16, builtin_eid::f32, builtin_eid::f64,
        builtin_eid::integer, builtin_eid::decimal
    };
    for (builtin_eid candidate : all_numeric_eids) {
        if (candidate == runtime_type) continue;
        if (!is_always_safe_runtime_conversion(runtime_type, candidate)) continue;
        if (!can_convert_constexpr_value_safely(literal_value, literal_type, candidate)) continue;
        return candidate;
    }

    THROW_INTERNAL_ERROR("widen_for_literal_fit: no common safe numeric type"sv);
}

// Can a decimal constant initialize a value of `target_type` (f16, f32, f64)? It is rounded to the nearest value of the type,
// as a floating literal of other languages is, so only a value beyond the type's range can't.
bool is_in_floating_range(numetron::decimal_view value, builtin_eid target_type);

// The type of a division or a remainder of a runtime `runtime_type` and a decimal constant. These two have no runtime form
// for `decimal`, which the other operators take, so beside a floating operand the constant is rounded to the operand's
// type. `decimal` (an error for the caller) beside any other operand, and if the constant is out of the type's range or
// would become 0.
builtin_eid type_with_decimal_operand_of_division(builtin_eid runtime_type, numetron::decimal_view literal_value);

// `value` (a number or a bool) as `target_type`: the runtime form of an implicit cast, for the pairs of
// is_always_safe_runtime_conversion.
smart_blob convert_numeric(smart_blob const& value, builtin_eid target_type);

smart_blob integer_view_to_numeric(numetron::integer_view source_val, builtin_eid target_type);

template <typename T>
requires(std::is_floating_point_v<T> || std::is_same_v<numetron::float16, T> || std::is_same_v<numetron::decimal_view, T>)
smart_blob floating_point_to_numeric(T source_val, builtin_eid target_type)
{
    switch (target_type) {
    case builtin_eid::f16:
        return f16_blob_result(numetron::float16_cast(source_val));
    case builtin_eid::f32:
        return f32_blob_result(static_cast<float>(source_val));
    case builtin_eid::f64:
        return f64_blob_result(static_cast<double_t>(source_val));
    case builtin_eid::decimal:
        if constexpr (std::is_same_v<numetron::decimal_view, T>) {
            return decimal_blob_result(source_val);
        } else {
            return smart_blob{ decimal_blob_result(numetron::decimal_view{ source_val }) }.allocate(); // the shortest decimal, as at run time
        }
    default:
        // all integral types here
        if constexpr (std::is_floating_point_v<T> || std::is_same_v<numetron::float16, T>) {
            if (source_val >= 0) {
                numetron::integer ival = static_cast<numetron::integer>((uint64_t)(double)source_val);
                return integer_view_to_numeric(ival, target_type);
            } else {
                numetron::integer ival = static_cast<numetron::integer>((int64_t)(double)source_val);
                return integer_view_to_numeric(ival, target_type);
            }
        } else {
            numetron::integer ival = static_cast<numetron::integer>(source_val);
            return integer_view_to_numeric(ival, target_type);
        }
    }
}

} // namespace annium
