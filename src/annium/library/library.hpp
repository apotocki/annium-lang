//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "annium/vm/annium_vm.hpp"

namespace annium {

void annium_error(vm::context&);
void annium_assert(vm::context&);
void annium_get_frame_stack_height(vm::context&);

void annium_any_equal(vm::context&);
void annium_decimal_equal(vm::context&);
void annium_numeric_less(vm::context&);
void annium_tostring(vm::context&);
void annium_to_fancy_string(vm::context&);
void annium_print_string(vm::context&);
void annium_concat(vm::context&);
void annium_arrayify(vm::context&);
void annium_unfold(vm::context&);
void annium_array_size(vm::context&);
void annium_array_tail(vm::context&);
void annium_array_at(vm::context&);
void annium_array_set_at(vm::context&);

void annium_ref_of(vm::context&);
void annium_ref_get(vm::context&);
void annium_ref_set(vm::context&);
void annium_ref_rebind(vm::context&);
void annium_ref_at(vm::context&);

void annium_string_empty(vm::context&);
void annium_string_size(vm::context&);

void annium_create_callable(vm::context&);
void annium_create_extern_object(vm::context&);
void annium_set_object_property(vm::context&);
void annium_get_object_property(vm::context&);
void annium_invoke(vm::context&);
void annium_invoke_void(vm::context&);
void annium_invoke_object(vm::context&);
void annium_invoke_callable(vm::context&);

void annium_logical_not(vm::context&);
void annium_unary_minus(vm::context&);
//void annium_concat_string(vm::context&);

void annium_operator_plus_numeric(vm::context&);

void annium_operator_minus_integer(vm::context&);
void annium_operator_minus_numeric(vm::context&);
void annium_operator_mul_numeric(vm::context&);
void annium_operator_div_numeric(vm::context&);
void annium_operator_mod_numeric(vm::context&);
void annium_operator_bitand_numeric(vm::context&);
void annium_operator_bitor_numeric(vm::context&);
void annium_operator_bitand_bool(vm::context&);
void annium_operator_bitor_bool(vm::context&);
void annium_operator_bitxor_numeric(vm::context&);
void annium_operator_bitxor_bool(vm::context&);
void annium_operator_shift_left_numeric(vm::context&);
void annium_operator_shift_right_numeric(vm::context&);
void annium_divide_decimal_rounded(vm::context&);

void annium_to_integer(vm::context&);
void annium_str2dec(vm::context&);
void annium_int2dec(vm::context&);
void annium_convert_numeric(vm::context&);
void annium_int2flt(vm::context&);

void annium_numeric_to_i8(vm::context&);
void annium_numeric_to_ui8(vm::context&);
void annium_numeric_to_i16(vm::context&);
void annium_numeric_to_ui16(vm::context&);
void annium_numeric_to_i32(vm::context&);
void annium_numeric_to_ui32(vm::context&);
void annium_numeric_to_i64(vm::context&);
void annium_numeric_to_ui64(vm::context&);

void annium_numeric_to_f16(vm::context&);
void annium_numeric_to_f32(vm::context&);
void annium_numeric_to_f64(vm::context&);
void annium_numeric_to_decimal(vm::context&);

void annium_numeric_sqrt(vm::context&);
void annium_numeric_log(vm::context&);
void annium_numeric_floor(vm::context&);
void annium_numeric_ceil(vm::context&);
void annium_numeric_pow(vm::context&);
void annium_numeric_round(vm::context&);
void annium_numeric_round_digits(vm::context&);
void annium_numeric_to_fixed(vm::context&);

void annium_f16_infinity(vm::context&);
void annium_f32_infinity(vm::context&);
void annium_f64_infinity(vm::context&);
void annium_f16_nan(vm::context&);
void annium_f32_nan(vm::context&);
void annium_f64_nan(vm::context&);

}
