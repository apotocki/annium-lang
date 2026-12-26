//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

// Auto-generated file. Do not edit manually.
#pragma once


#include <string_view>
#include <stdexcept>

namespace annium {

inline std::string_view to_string_view(unary_operator_type value) noexcept {
    using namespace std::string_view_literals;
    switch (value) {
    case unary_operator_type::NEGATE: return "NEGATE"sv;
    case unary_operator_type::DEREF: return "DEREF"sv;
    case unary_operator_type::ELLIPSIS: return "ELLIPSIS"sv;
    case unary_operator_type::MINUS: return "MINUS"sv;
    default: return ""sv;
    }
}

inline bool is_valid(unary_operator_type value) noexcept {
    switch (value) {
    case unary_operator_type::NEGATE:
    case unary_operator_type::DEREF:
    case unary_operator_type::ELLIPSIS:
    case unary_operator_type::MINUS:
        return true;
    default:
        return false;
    }
}

inline unary_operator_type parse_unary_operator_type(std::string_view str) {
    using namespace std::string_view_literals;
    std::string_view key = str;
    if (key == "NEGATE"sv) return unary_operator_type::NEGATE;
    if (key == "DEREF"sv) return unary_operator_type::DEREF;
    if (key == "ELLIPSIS"sv) return unary_operator_type::ELLIPSIS;
    if (key == "MINUS"sv) return unary_operator_type::MINUS;
    throw std::invalid_argument("Unknown unary_operator_type value: " + std::string(str));
}

}


#include <string_view>
#include <stdexcept>
#include <algorithm>
#include <utility>

namespace annium {

inline std::string_view to_string_view(binary_operator_type value) noexcept {
    using namespace std::string_view_literals;
    switch (value) {
    case binary_operator_type::ASSIGN: return "ASSIGN"sv;
    case binary_operator_type::LOGIC_AND: return "LOGIC_AND"sv;
    case binary_operator_type::LOGIC_OR: return "LOGIC_OR"sv;
    case binary_operator_type::BIT_OR: return "BIT_OR"sv;
    case binary_operator_type::BIT_XOR: return "BIT_XOR"sv;
    case binary_operator_type::BIT_AND: return "BIT_AND"sv;
    case binary_operator_type::SHIFT_LEFT: return "SHIFT_LEFT"sv;
    case binary_operator_type::SHIFT_RIGHT: return "SHIFT_RIGHT"sv;
    case binary_operator_type::CONCAT: return "CONCAT"sv;
    case binary_operator_type::PLUS: return "PLUS"sv;
    case binary_operator_type::MINUS: return "MINUS"sv;
    case binary_operator_type::MUL: return "MUL"sv;
    case binary_operator_type::DIV: return "DIV"sv;
    case binary_operator_type::MOD: return "MOD"sv;
    case binary_operator_type::EQ: return "EQ"sv;
    case binary_operator_type::NE: return "NE"sv;
    case binary_operator_type::LESS: return "LESS"sv;
    case binary_operator_type::LESS_EQ: return "LESS_EQ"sv;
    case binary_operator_type::GREATER: return "GREATER"sv;
    case binary_operator_type::GREATER_EQ: return "GREATER_EQ"sv;
    case binary_operator_type::CAST: return "CAST"sv;
    default: return ""sv;
    }
}

inline bool is_valid(binary_operator_type value) noexcept {
    switch (value) {
    case binary_operator_type::ASSIGN:
    case binary_operator_type::LOGIC_AND:
    case binary_operator_type::LOGIC_OR:
    case binary_operator_type::BIT_OR:
    case binary_operator_type::BIT_XOR:
    case binary_operator_type::BIT_AND:
    case binary_operator_type::SHIFT_LEFT:
    case binary_operator_type::SHIFT_RIGHT:
    case binary_operator_type::CONCAT:
    case binary_operator_type::PLUS:
    case binary_operator_type::MINUS:
    case binary_operator_type::MUL:
    case binary_operator_type::DIV:
    case binary_operator_type::MOD:
    case binary_operator_type::EQ:
    case binary_operator_type::NE:
    case binary_operator_type::LESS:
    case binary_operator_type::LESS_EQ:
    case binary_operator_type::GREATER:
    case binary_operator_type::GREATER_EQ:
    case binary_operator_type::CAST:
        return true;
    default:
        return false;
    }
}

inline binary_operator_type parse_binary_operator_type(std::string_view str) {
    using namespace std::string_view_literals;
    std::string_view key = str;
    static constexpr std::pair<std::string_view, binary_operator_type> table[] = {
        { "ASSIGN"sv, binary_operator_type::ASSIGN },
        { "BIT_AND"sv, binary_operator_type::BIT_AND },
        { "BIT_OR"sv, binary_operator_type::BIT_OR },
        { "BIT_XOR"sv, binary_operator_type::BIT_XOR },
        { "CAST"sv, binary_operator_type::CAST },
        { "CONCAT"sv, binary_operator_type::CONCAT },
        { "DIV"sv, binary_operator_type::DIV },
        { "EQ"sv, binary_operator_type::EQ },
        { "GREATER"sv, binary_operator_type::GREATER },
        { "GREATER_EQ"sv, binary_operator_type::GREATER_EQ },
        { "LESS"sv, binary_operator_type::LESS },
        { "LESS_EQ"sv, binary_operator_type::LESS_EQ },
        { "LOGIC_AND"sv, binary_operator_type::LOGIC_AND },
        { "LOGIC_OR"sv, binary_operator_type::LOGIC_OR },
        { "MINUS"sv, binary_operator_type::MINUS },
        { "MOD"sv, binary_operator_type::MOD },
        { "MUL"sv, binary_operator_type::MUL },
        { "NE"sv, binary_operator_type::NE },
        { "PLUS"sv, binary_operator_type::PLUS },
        { "SHIFT_LEFT"sv, binary_operator_type::SHIFT_LEFT },
        { "SHIFT_RIGHT"sv, binary_operator_type::SHIFT_RIGHT },
    };
    auto it = std::lower_bound(std::begin(table), std::end(table), key,
        [](const auto& p, std::string_view s) { return p.first < s; });
    if (it != std::end(table) && it->first == key)
        return it->second;
    throw std::invalid_argument("Unknown binary_operator_type value: " + std::string(str));
}

}
