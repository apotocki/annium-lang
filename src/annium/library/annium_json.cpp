//  Annium programming language (c) by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#include "sonia/config.hpp"
#include "json.hpp"

#include <iterator>
#include <sstream>

#include "sonia/utility/parsers/utility.hpp"
#include "sonia/utility/parsers/json/lexertl_lexer.hpp"
#include "sonia/utility/parsers/json/model.hpp"
#include "sonia/utility/parsers/json/parser.hpp"

namespace annium {

void json_library::do_registration(registrar_type& mr)
{
    mr.register_method<&json_library::escape>("escape"sv);
    mr.register_method<&json_library::quote>("quote"sv);
    mr.register_method<&json_library::parse>("parse"sv);
    mr.register_method<&json_library::object>("object"sv);
    mr.register_method<&json_library::array>("array"sv);
    mr.register_method<&json_library::stringify>("stringify"sv);
}

void json_builder::do_registration(registrar_type& mr)
{
    mr.register_method<&json_builder::set>("set"sv);
    mr.register_method<&json_builder::push>("push"sv);
    mr.register_method<&json_builder::node>("node"sv);
}

void json_node::do_registration(registrar_type& mr)
{
    mr.register_method<&json_node::get>("get"sv);
    mr.register_method<&json_node::size>("size"sv);
    mr.register_method<&json_node::has>("has"sv);
    mr.register_method<&json_node::keys>("keys"sv);
    mr.register_method<&json_node::type>("type"sv);
    mr.register_method<&json_node::stringify>("stringify"sv);
}

namespace {

blob_result owned_string_result(string_view s)
{
    smart_blob r{ string_blob_result(s) };
    r.allocate();
    return r.detach();
}

void append_quoted(std::string& out, string_view s)
{
    out.push_back('"');
    parsers::escape_json_string(s.begin(), s.end(), std::back_inserter(out));
    out.push_back('"');
}

// JSON text of a value (compact, strings escaped)
void write_json(std::string& out, json_value const& v)
{
    switch (v.type()) {
    case json_value_type::null: out += "null"; break;
    case json_value_type::boolean: out += v.get_bool() ? "true" : "false"; break;
    case json_value_type::number: {
        std::ostringstream ss;
        ss << v.get_number();
        out += ss.str();
        break;
    }
    case json_value_type::string: append_quoted(out, v.get_string()); break;
    case json_value_type::array: {
        out.push_back('[');
        bool first = true;
        for (json_value const& e : v.get_array()) {
            if (!first) out.push_back(',');
            first = false;
            write_json(out, e);
        }
        out.push_back(']');
        break;
    }
    case json_value_type::object: {
        out.push_back('{');
        bool first = true;
        for (auto const& item : v.get_object().items()) {
            if (!first) out.push_back(',');
            first = false;
            append_quoted(out, item.first);
            out.push_back(':');
            write_json(out, item.second);
        }
        out.push_back('}');
        break;
    }
    }
}

}

// bootstrap.ann's `enum json::value { Null, Bool(value: bool), Number(value: decimal),
// String(value: string), Array(node: object), Object(node: object) }`: a mixed union at run time,
// [the case's value, the case's ordinal (u64)]; a struct case of one runtime field is that field's
// value, the bare case Null nothing (nil). The ordinals follow the enum's declaration order.
blob_result json_node::to_value(json_value const* v)
{
    enum : uint64_t { null_case, bool_case, number_case, string_case, array_case, object_case };
    blob_result parts[2];
    uint64_t which = null_case;
    parts[0] = nil_blob_result();
    if (v) {
        switch (v->type()) {
        case json_value_type::null: break;
        case json_value_type::boolean: parts[0] = bool_blob_result(v->get_bool()); which = bool_case; break;
        case json_value_type::number: parts[0] = decimal_blob_result(v->get_number()); which = number_case; break;
        case json_value_type::string: parts[0] = owned_string_result(v->get_string()); which = string_case; break;
        case json_value_type::array: parts[0] = make_node(*v); which = array_case; break;
        case json_value_type::object: parts[0] = make_node(*v); which = object_case; break;
        }
    }
    parts[1] = ui64_blob_result(which);
    return array_blob_result(span<blob_result>{ parts, 2 }, true);
}

blob_result json_node::make_node(json_value const& v)
{
    return object_blob_result(shared_ptr<invocation::invocable>{ make_shared<json_node>(v) });
}

bool json_node::try_get_property(string_view propname, smart_blob& result) const
{
    if (invocable::try_get_property(propname, result)) return true;
    if (value_.type() != json_value_type::object) return false;
    result = smart_blob{ to_value(value_.get_object()[propname]) };
    return true;
}

json_value const* json_node::find(blob_result const& key) const
{
    if (contains_string(key)) {
        if (value_.type() != json_value_type::object) return nullptr;
        return value_.get_object()[as<string_view>(key)];
    }
    if (value_.type() != json_value_type::array) return nullptr;
    uint64_t index = as<uint64_t>(key);
    auto arr = value_.get_array();
    return index < arr.size() ? &arr[index] : nullptr;
}

blob_result json_node::get(smart_blob key) const
{
    return to_value(find(*key));
}

uint64_t json_node::size() const
{
    switch (value_.type()) {
    case json_value_type::array: return value_.get_array().size();
    case json_value_type::object: return value_.get_object().size();
    default: return 0;
    }
}

bool json_node::has(string_view key) const
{
    return value_.type() == json_value_type::object && value_.get_object()[key] != nullptr;
}

blob_result json_node::keys() const
{
    std::vector<blob_result> names;
    if (value_.type() == json_value_type::object) {
        for (auto const& item : value_.get_object().items()) {
            names.push_back(owned_string_result(item.first));
        }
    }
    return array_blob_result(span<blob_result>{ names }, true);
}

string_view json_node::type() const
{
    return value_.type() == json_value_type::array ? "array"sv : "object"sv;
}

blob_result json_node::stringify() const
{
    std::string out;
    write_json(out, value_);
    return owned_string_result(out);
}

blob_result json_library::parse(string_view text) const
{
    parsers::json::model model;
    try {
        parsers::parse<parsers::json::light_lexertl_lexer, parsers::json::parser>(model, text.data(), text.data() + text.size());
    } catch (std::exception const& e) {
        throw exception(std::string{ "json::parse: " } + e.what());
    }
    json_value doc = model.detach_result();
    if (doc.type() != json_value_type::array && doc.type() != json_value_type::object) {
        throw exception("json::parse: the document is not an array or an object"s);
    }
    return json_node::make_node(doc);
}

blob_result json_library::escape(string_view text) const
{
    std::string result;
    result.reserve(text.size());
    parsers::escape_json_string(text.begin(), text.end(), std::back_inserter(result));
    return owned_string_result(result);
}

blob_result json_library::quote(string_view text) const
{
    std::string result;
    result.reserve(text.size() + 2);
    result.push_back('"');
    parsers::escape_json_string(text.begin(), text.end(), std::back_inserter(result));
    result.push_back('"');
    return owned_string_result(result);
}

//// building: json::value -> json_value

namespace {

blob_result const& deref(blob_result const& b)
{
    blob_result const* p = &b;
    while (is_ref(p->type)) p = data_of<blob_result>(*p);
    return *p;
}

}

// The inverse of to_value: a json::value's run-time layout is [the case's value, its ordinal].
json_value json_node::from_value(blob_result const& b)
{
    blob_result const& v = deref(b);
    if (!is_array(v) || array_size_of<blob_result>(v) != 2) {
        throw exception("json: not a json::value"s);
    }
    blob_result const* parts = data_of<blob_result>(v);
    blob_result const& payload = deref(parts[0]);
    switch (as<uint64_t>(deref(parts[1]))) {
    case 0: return json_value{};
    case 1: return json_value(as<bool>(payload));
    case 2: return json_value(as<numetron::decimal_view>(payload));
    case 3: return json_value(as<string_view>(payload));
    case 4:
    case 5: {
        auto node = as<shared_ptr<json_node>>(payload);
        if (!node) throw exception("json: a node expected"s);
        return node->value();
    }
    default:
        throw exception("json: not a json::value case"s);
    }
}

blob_result json_library::object() const
{
    return object_blob_result(shared_ptr<invocation::invocable>{ make_shared<json_builder>(true) });
}

blob_result json_library::array() const
{
    return object_blob_result(shared_ptr<invocation::invocable>{ make_shared<json_builder>(false) });
}

blob_result json_library::stringify(smart_blob value) const
{
    std::string out;
    write_json(out, json_node::from_value(*value));
    return owned_string_result(out);
}

void json_builder::set(string_view key, smart_blob value)
{
    keys_.emplace_back(key);
    values_.push_back(json_node::from_value(*value));
}

void json_builder::push(smart_blob value)
{
    values_.push_back(json_node::from_value(*value));
}

blob_result json_builder::node() const
{
    if (is_object_) {
        return json_node::make_node(json_value(span<const std::string>{ keys_ }, span<const json_value>{ values_ }));
    }
    std::vector<json_value> copy = values_; // json_value(span<json_value>) takes a mutable span
    return json_node::make_node(json_value(span<json_value>{ copy }));
}

}
