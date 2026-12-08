//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#pragma once

#include "sonia/utility/invocation/invocable_registry.hpp"
#include "sonia/utility/json/value.hpp"

namespace annium {

using namespace sonia;

// The native side of the json library (bootstrap.ann's json::* functions, through the host's
// `__json` property, as std_object is behind `std`).
class json_library
    : public invocation::invocable
    , public invocation::registrar<json_library, invocation::invocable>
{
    using registrar_base_t = invocation::registrar<json_library, invocation::invocable>;
    using registrar_type = registrar_base_t::registrar_type;
    friend registrar_base_t;

    static void do_registration(registrar_type&);

public:
    json_library() = default;

    blob_result escape(string_view text) const; // the inside of a JSON string literal
    blob_result quote(string_view text) const;  // a JSON string literal: escape() in quotes
    blob_result parse(string_view text) const;  // the document (an array or an object): a json_node
    blob_result object() const;                 // a json_builder of an object
    blob_result array() const;                  // a json_builder of an array
    blob_result stringify(smart_blob value) const; // JSON text of a json::value
};

// A parsed JSON array or object (json::parse). A member is found by a key: a string for an
// object's member, an integer for an array's element. get(key), and a property (`node.name`),
// give the member as bootstrap.ann's `json::value` (a structural enum: Null - also for a missing
// member -, Bool, Number, String, Array, Object; the last two hold another json_node).
class json_node
    : public invocation::invocable
    , public invocation::registrar<json_node, invocation::invocable>
{
    using registrar_base_t = invocation::registrar<json_node, invocation::invocable>;
    using registrar_type = registrar_base_t::registrar_type;
    friend registrar_base_t;

    static void do_registration(registrar_type&);

public:
    // parentheses: json_value{ v } would be the initializer_list constructor, an array of v
    explicit json_node(json_value v) : value_(std::move(v)) {}

    bool try_get_property(string_view propname, smart_blob& result) const override;

    blob_result get(smart_blob key) const;   // json::value; Null when absent
    uint64_t size() const;                   // the number of elements or members
    bool has(string_view key) const;         // an object has the member
    blob_result keys() const;                // an object's member names, [string]
    string_view type() const;                // "array" or "object"
    blob_result stringify() const;           // the node as JSON text

    static blob_result to_value(json_value const*); // json::value (Null for nullptr)
    static json_value from_value(blob_result const&); // json::value -> json_value
    static blob_result make_node(json_value const&); // a json_node object

    json_value const& value() const noexcept { return value_; }

private:
    json_value value_;

    json_value const* find(blob_result const& key) const;
};

// Collects an object's members (set) or an array's elements (push), each a json::value, into a
// json_node (node): bootstrap.ann's json::from builds a struct's or an array's json::value so.
class json_builder
    : public invocation::invocable
    , public invocation::registrar<json_builder, invocation::invocable>
{
    using registrar_base_t = invocation::registrar<json_builder, invocation::invocable>;
    using registrar_type = registrar_base_t::registrar_type;
    friend registrar_base_t;

    static void do_registration(registrar_type&);

public:
    explicit json_builder(bool is_object) : is_object_{ is_object } {}

    void set(string_view key, smart_blob value);
    void push(smart_blob value);
    blob_result node() const;

private:
    bool is_object_;
    std::vector<std::string> keys_;
    std::vector<json_value> values_;
};

}
