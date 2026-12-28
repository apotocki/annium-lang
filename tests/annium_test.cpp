//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#define TEST_FOLDER "annium_suite_test"

#include "sonia/config.hpp"

#include <fstream>
#include <atomic>
#include <chrono>
#include <functional>
#include <iterator>
#include <map>
#include <thread>
#include <utility>
#include <vector>

#include "sonia/fibers/fiber.hpp"
#include "sonia/fibers/operations.hpp"
#include "sonia/small_vector.hpp"

#include "applied/sonia_test.hpp"

#include "sonia/filesystem.hpp"
#include "sonia/shared_ptr.hpp"

#include "sonia/utility/parsers/json/lexertl_lexer.hpp"
#include "sonia/utility/parsers/json/model.hpp"
#include "sonia/utility/parsers/json/parser.hpp"

#include "applied/sonia_test.hpp"
#include "applied/scoped_services.hpp"

#include "annium/annium.hpp"
#include "annium/vm/image.hpp"

#include "sonia/mvvm/annium_view_model.hpp"

using namespace sonia;

namespace {

    void get_configuration(std::ostream& os)
    {
        os <<
            "{"
            "   hosts: ["
            "       {"
            "           name: 'default',"
            "           services: []"
            "       }"
            "   ],"
            "   services: {"
            "       http-static-application-factory: { factory: 'prime', layer: 0, parameters: {name: 'http-static'} },"
            "       http-connector-factory: { factory: 'prime', layer: 0, parameters: {name: 'http-server'} },"
            "       net-server-factory: { factory: 'prime', layer: 0, parameters: { name: 'net-server' } },"
            "       http-auth-factory: { factory: 'prime', layer: 0, parameters: {name: 'http-auth'} },"
            "       efs-factory: { factory: 'efs-core', layer: 0, parameters: { name: 'efs' } },"
            "       web-fe-factory: { factory: 'efs-core', layer: 0, parameters: {name: 'web-fe'} },"
            "       scheduler-factory: { factory: 'prime', layer: 0, parameters: { name: 'scheduler' } },"
            "       io-factory: { factory: 'prime', layer: 0, parameters: { name: 'io' } },"
            "       ui-factory: { factory: 'ui', layer: 0, parameters: { name: 'ui-manager' } }"
            "   },"
            "   bundles: {"
            "       prime: {lib: 'sonia-prime'}"
            "   }"
            "}";
    }
}
#if 0
struct pause_alloc_hook {
    _CRT_ALLOC_HOOK newhook_;
    pause_alloc_hook() : newhook_(_CrtSetAllocHook(0)) {}

    ~pause_alloc_hook() {
        _CrtSetAllocHook(newhook_);
    }
};

int counter = 0;
int AllocHook(int allocType, void* userData, size_t size, int
    blockType, long requestNumber, const unsigned char* filename, int
    lineNumber)
{
    if (size == 80) {
        pause_alloc_hook guard_;
        std::cout << size << ", req# " << requestNumber << ", c: " << counter << "\n";
        if (counter == 317) {
            int k = 0;
        }
        ++counter;
    }

    //if (!size) return TRUE;
    //pause_alloc_hook guard_;
    //std::cout << size << "\n";

    return TRUE;
}

#endif

class test_object
    : public sonia::invocation::invocable
    , public invocation::registrar<test_object>
{
    using base_t = invocation::registrar<test_object>;
    using registrar_type = base_t::registrar_type;
    friend base_t;

    std::string name_;

public:
    static void do_registration(registrar_type& mr)
    {
        mr.register_property("name", [](test_object const& self) -> blob_result {
                return smart_blob{ string_blob_result(self.name_) }.allocate().detach();
            },
            [](test_object& self, blob_result const& val) {
                self.name_ = as<std::string>(val);
            }
        );
    }

    explicit test_object(std::string name) : name_(std::move(name)) {}
};

class annium_test_model 
    : public annium_view_model
    , public invocation::registrar<annium_test_model, annium_view_model>
{
    using base_t = invocation::registrar<annium_test_model, annium_view_model>;
    using registrar_type = base_t::registrar_type;
    friend base_t;

public:
    std::ostringstream output;
    smart_blob eftor_;

    smart_blob callable_;

    annium_test_model()
    {
        set_cout_writer([this](string_view str) { output << str; });
    }

    blob_result create_object(string_view name)
    {
        return object_blob_result(make_shared<test_object>(std::string(name)));
    }

    blob_result iv_call(int arg)
    {
        output << "iv_call("sv << std::dec << arg << ")"sv;
        return {};
    }

    blob_result eftor_call(string_view arg)
    {
        if (eftor_.is_nil()) {
            throw exception("Eftor function is not set");
        }
        blob_result argblob = string_blob_result(arg);
        smart_blob res = this->annium::language::invoke(*eftor_, span{ &argblob, 1 });
        //smart_blob res { string_blob_result(arg) };
        //res.allocate();
        return res.detach();
    }
    
    //std::string eftor_call(string_view arg)
    //{
    //    if (eftor_.is_nil()) {
    //        throw exception("Eftor function is not set");
    //    }
    //    return to_string(arg);
    //}

    blob_result c0_call() {
        using callable_t = invocation::wrapper_object<shared_ptr<invocation::callable>>;
        callable_t & obj = callable_.as<callable_t>();
        obj.value->invoke({});
        return nil_blob_result();
    }

    // runs eftor within the current run and ignores its error; what it was goes to `nested_error`
    blob_result nested_call()
    {
        blob_result argblob = string_blob_result("x"sv);
        smart_blob f = eftor_;
        smart_blob res = this->annium::language::invoke(*f, span{ &argblob, 1 });
        if (res->type == blob_type::error) nested_error = as<std::string>(*res);
        return nil_blob_result();
    }

    std::string nested_error;
    std::map<std::string, smart_blob> functions; // of the program, by name: `NAME_fn = NAME`
    std::function<void()> on_host_call;

    int countdown_calls = 0;

    bool countdown(int n)
    {
        if (++countdown_calls < n) return true;
        countdown_calls = 0;
        return false;
    }

    blob_result host_call()
    {
        if (on_host_call) on_host_call();
        return nil_blob_result();
    }

    static void do_registration(registrar_type& mr)
    {
        mr.register_method<&annium_test_model::nested_call>("nested_call");
        mr.register_method<&annium_test_model::host_call>("host_call");
        mr.register_method<&annium_test_model::countdown>("countdown");
        mr.register_property("eftor",
            [](annium_test_model const& self) -> blob_result {
                return smart_blob{ self.eftor_ }.detach();
            },
            [](annium_test_model& self, blob_result const& val) {
                self.eftor_ = val;
            }
        );

        auto function_property = [&mr]<size_t N>(char const (&prop)[N], char const* name) {
            mr.register_property(prop,
                [name](annium_test_model const& self) -> blob_result { return smart_blob{ self.functions.at(name) }.detach(); },
                [name](annium_test_model& self, blob_result const& val) { self.functions[name] = val; });
        };
        function_property("act_fn", "act");
        function_property("nest_fn", "nest");
        function_property("ignore_fn", "ignore");
        function_property("ignore_only_fn", "ignore_only");
        function_property("spend_fn", "spend");
        function_property("host_forever_fn", "host_forever");

        mr.register_property("c0",
            [](annium_test_model const& self) -> blob_result {
                return smart_blob{ self.callable_ }.detach();
            },
            [](annium_test_model& self, blob_result const& val) {
                self.callable_ = val;
            }
        );

        mr.register_method<&annium_test_model::eftor_call>("eftor_call");
        mr.register_method<&annium_test_model::iv_call>("iv_call");
        mr.register_method<&annium_test_model::c0_call>("c0_call");
        mr.register_method<&annium_test_model::create_object>("create_object");
    }
    
};

// Loads into the same environment one after another (a builder loads its script, then evaluates code in its scope)
void annium_reload_test()
{
    using callable_t = invocation::wrapper_object<shared_ptr<invocation::callable>>;

    // every load runs its own code (an unregistered main had the code of the first load's main: a second load ran the
    // first one again); the load's arguments $0.., $$ are set anew (were "`::$$`: identifier redefinition")
    {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        ml->load_code("print(\"a\");"sv);
        ml->load_code("print(\"b\");"sv);
        ml->load_code("print(\"c\");"sv);
        BOOST_CHECK_EQUAL("abc"sv, ml->output.str());
    }

    // eval: an expression in the scope of what is loaded, statements, the same expression again
    {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        ml->load_code("fn greet($name: string) -> string { return \"hi, \" .. $name; }"sv);
        for (int i = 0; i < 2; ++i) {
            smart_blob r = ml->eval("greet(\"Bob\")"sv, false);
            BOOST_REQUIRE(r->type != blob_type::error);
            BOOST_CHECK_EQUAL("hi, Bob", from_blob<std::string>()(*r));
        }
        smart_blob r = ml->eval("print(greet(\"Alice\"))"sv, true);
        BOOST_CHECK(r->type != blob_type::error);
        BOOST_CHECK_EQUAL("hi, Alice"sv, ml->output.str());
    }

    // a lambda handed over to a callable extern by a load after the first one
    {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        ml->load_code("extern var c0: callable;"sv);
        for (string_view text : { "1"sv, "2"sv }) {
            ml->output.str(std::string{});
            std::string var = "l" + std::string{ text };
            std::string code = "let " + var + ": ()->() = fn() => print(\"" + std::string{ text } + "\"); c0 = " + var + ";";
            ml->load_code(string_view{ code.data(), code.size() });
            BOOST_REQUIRE(!ml->callable_.is_nil());
            smart_blob r = ml->callable_.as<callable_t>().value->invoke({});
            BOOST_CHECK_MESSAGE(r->type != blob_type::error, "the lambda of the load " << text << ": " << *r);
            BOOST_CHECK_EQUAL(text, ml->output.str());
        }
    }
}

// code that must fail, at compile time or at run time, and what the error says
void annium_error_test()
{
    static constexpr std::pair<string_view, string_view> cases[] = {
        // a shift count: a constant is checked at compile time
        { "let r = 1 << -1;"sv, "a shift count can't be negative"sv },
        { "let a: i32 = runtime_cast(1); let r = a >> -1;"sv, "a shift count can't be negative"sv },
        { "let n: i8 = runtime_cast(-1); let r = 1 << n;"sv, "a shift count can't be negative"sv },
        { "let n: integer = runtime_cast(-100000000000000000000); let a: u8 = runtime_cast(1); let r = a >> n;"sv, "a shift count can't be negative"sv },
        { "let r = 1 << 1048577;"sv, "more than 1048576 bits"sv },
        { "let a: integer = runtime_cast(1); let r = a << 1048577;"sv, "more than 1048576 bits"sv },
        { "let n: integer = runtime_cast(100000000000000000000); let r = 1 << n;"sv, "more than 1048576 bits"sv },
        // the operands are integers (and bools for ^)
        { "let r = 1.5 << 1;"sv, "an integer type"sv },
        { "let r = 1 << 1.5;"sv, "an integer type"sv },
        { "let a: f64 = runtime_cast(1.5); let r = a >> 1;"sv, "an integer type"sv },
        { "let a: decimal = runtime_cast(1.5); let r = a ^ 1;"sv, "an integer type"sv },
        { "let r = \"a\" << 1;"sv, "an integer type"sv },
        { "let r = true << 1;"sv, "an integer type"sv },
        { "let r = \"a\" ^ \"b\";"sv, "an integer type"sv },
        { "let r = true ^ 1;"sv, "a bool value"sv },
        // a hexadecimal literal needs a digit after 0x, and what follows its digits is a token of its own
        { "let r = 0x;"sv, "syntax error"sv },
        { "let r = 0xFG;"sv, "syntax error"sv },
        // a decimal literal as another type: out of its range; an integer type also doesn't round
        { "let r: f64 = 1e400;"sv, "without loss of precision"sv },
        { "let r: f64 = 1e999999999;"sv, "without loss of precision"sv },
        { "let r: f32 = 1e39;"sv, "without loss of precision"sv },
        { "let r: u8 = 1000.0;"sv, "without loss of precision"sv },
        { "let r: u64 = 1e999999999;"sv, "without loss of precision"sv },
        { "let r: i32 = 1.5;"sv, "without loss of precision"sv },
        // the divisions of decimals that have no result
        { "let r = 1.0 / 3.0;"sv, "no exact, finite result"sv },
        { "let a: i32 = runtime_cast(1); let r = a / 2.0;"sv, "runtime division is not defined for decimal"sv },
        { "let a: f32 = runtime_cast(1); let r = a / 1e300;"sv, "runtime division is not defined for decimal"sv },
        { "let a: f64 = runtime_cast(1); let r = a / 1e-400;"sv, "runtime division is not defined for decimal"sv },
        // a constant of a floating type is cast by its value
        { "let a: f64 = 0.1; let r: f32 = a;"sv, "without loss of precision"sv },
        { "let a: f64 = 1.5; let r: i32 = a;"sv, "without loss of precision"sv },
        { "let a: f64 = 300.0; let r: u8 = a;"sv, "without loss of precision"sv },
        { "let r: integer = f64.nan;"sv, "without loss of precision"sv },
        // a decimal isn't cast to a floating type implicitly
        { "let a: f64 = runtime_cast(1); let r: f64 = a + 0.5;"sv, "Use `numeric_cast`"sv },
        { "let a: f64 = runtime_cast(1); let r = (a + 0.5) as f64;"sv, "Use `numeric_cast`"sv },
        { "fn f($x: runtime f64) -> f64 { return $x + 0.05; } let r = f(runtime_cast(1));"sv, "Use `numeric_cast`"sv },
        { "fn f($x: runtime f64) => $x; let a: decimal = runtime_cast(1); let r = f(a);"sv, "Use `numeric_cast`"sv },
        { "let a: i64 = runtime_cast(1); let r: i32 = a;"sv, "Use `numeric_cast`"sv },
        { "let r = 1.5 % 1.0;"sv, "modulo is not defined for decimal"sv },
        { "let a: i32 = runtime_cast(1); let r = a / 0.1;"sv, "runtime division is not defined for decimal"sv },
        { "let a: i32 = runtime_cast(1); let r = a % 0.1;"sv, "modulo is not defined for decimal"sv },
    };
    for (auto const& [code, message] : cases) {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        std::string what;
        try {
            ml->load_code(code);
        } catch (std::exception const& e) {
            what = e.what();
        }
        BOOST_CHECK_MESSAGE(what.find(message) != std::string::npos, code << ": expected an error with '" << message << "', got: " << what);
    }
}

// the limits of the runs and the cancel; `image`: the program comes from a precompiled image
void annium_run_limits_test(bool image)
{
    using annium::run_limits;
    using annium::run_status;
    using callable_t = invocation::wrapper_object<shared_ptr<invocation::callable>>;
    using model_ptr = shared_ptr<final_view_model<annium_test_model>>;
    static constexpr uint64_t budget = 10000;

    // eftor($0: what to do) is a function of the program
    static constexpr string_view program = R"#(
extern var eftor: (string)->string;
extern fn eftor_call(runtime string)->string;
extern fn nested_call();
extern fn host_call();

fn loop($n: runtime integer)->() { let i: integer = runtime_cast(0); while i < $n { i = i + 1; } }
fn forever()->() { while true {} }
fn recursive($n: runtime integer)->integer { if $n == 0 { return 0; } return 1 + recursive($n - 1); }
fn endless($n: runtime integer)->integer { return 1 + endless($n + 1); }
fn ping($n: runtime integer)->integer { return 1 + pong($n); }
fn pong($n: runtime integer)->integer { return 1 + ping($n); }

fn act($what: string)->string {
    if $what == "forever" { forever(); }
    if $what == "loop" { loop(100); }
    if $what == "recursive" { recursive(50); }
    if $what == "endless" { endless(0); }
    if $what == "pingpong" { ping(0); }
    if $what == "host" { host_call(); }
    if $what == "host loop" { host_call(); loop(10); }
    if $what == "error" { let a: integer = runtime_cast(1); let n: integer = runtime_cast(-1); let r = a << n; }
    return "ok";
}
fn nest($what: string)->string { return eftor_call($what); }
fn ignore($what: string)->string { nested_call(); loop(10); return "ok"; }
fn ignore_only($what: string)->string { nested_call(); return "ok"; }
fn spend($what: string)->string { loop(100000); return "ok"; }

fn host_forever($what: string)->string { host_call(); forever(); return "ok"; }

extern var host_forever_fn: any;
host_forever_fn = host_forever as (string)->string;
extern var act_fn: any;
extern var nest_fn: any;
extern var ignore_fn: any;
extern var ignore_only_fn: any;
extern var spend_fn: any;
act_fn = act as (string)->string;
nest_fn = nest as (string)->string;
ignore_fn = ignore as (string)->string;
ignore_only_fn = ignore_only as (string)->string;
spend_fn = spend as (string)->string;
)#";
    fs::path imagepath = fs::path{ TEST_FOLDER } / ("limits" + std::string{ annium::image_file_extension });
    if (image) {
        fs::path srcpath = fs::path{ TEST_FOLDER } / "limits.ann";
        std::ofstream{ srcpath, std::ios::binary } << program;
        std::make_shared<final_view_model<annium_test_model>>()->build_image(srcpath, imagepath);
    }
    auto new_model = [&]() -> model_ptr {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        if (image) ml->load_image(imagepath); else ml->load_code(program);
        BOOST_CHECK(annium::language::last_run_status() == run_status::ok);
        return ml;
    };
    // returns the result, or the error
    auto run = [](model_ptr const& ml, string_view fn, string_view what) -> std::string {
        blob_result arg = string_blob_result(what);
        smart_blob f = ml->functions.at(std::string{ fn });
        smart_blob r = ml->annium::language::invoke(*f, span{ &arg, 1 });
        return as<std::string>(*r);
    };
    auto check = [&run](model_ptr const& ml, string_view fn, string_view what, run_status expected, string_view message = "ok"sv) {
        std::string r = run(ml, fn, what);
        run_status status = annium::language::last_run_status();
        BOOST_CHECK_MESSAGE(status == expected && r.find(message) != std::string::npos,
            fn << "(" << what << "): the status " << (int)status << " (expected " << (int)expected << "), " << r);
        // the instance stays usable
        if (expected != run_status::ok) {
            BOOST_CHECK_EQUAL(run(ml, "act", "loop"), "ok");
            BOOST_CHECK(annium::language::last_run_status() == run_status::ok);
        }
    };
    static constexpr string_view steps_message = "more than 10000 steps"sv, depth_message = "deeper than 100"sv,
        nested_message = "the runs are nested deeper than 8"sv, cancel_message = "the run is cancelled"sv;

    // each limit alone
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .steps = budget });
        check(ml, "act", "forever", run_status::out_of_steps, steps_message);
        check(ml, "act", "endless", run_status::out_of_steps, steps_message);
        check(ml, "act", "error", run_status::error, "a shift count can't be negative"sv);
        ml->set_run_limits(run_limits{ .call_depth = 100 });
        check(ml, "act", "endless", run_status::too_deep, depth_message);
        check(ml, "act", "pingpong", run_status::too_deep, depth_message);
        check(ml, "act", "recursive", run_status::ok);
        ml->set_run_limits(run_limits{});
        check(ml, "spend", "", run_status::ok);
    }

    // the exact border of the budget: the least one that the run passes with, and one step less
    {
        auto ml = new_model();
        uint64_t lo = 0, hi = budget; // lo fails (100 turns at least), hi passes
        while (hi - lo > 1) {
            uint64_t mid = (lo + hi) / 2;
            if (!mid) break;
            ml->set_run_limits(run_limits{ .steps = mid });
            run(ml, "act", "loop");
            (annium::language::last_run_status() == run_status::ok ? hi : lo) = mid;
        }
        BOOST_CHECK_MESSAGE(hi >= 100 && hi < 1000, "a loop of 100 turns takes " << hi << " steps");
        ml->set_run_limits(run_limits{ .steps = hi });
        for (int i = 0; i < 3; ++i) check(ml, "act", "loop", run_status::ok); // every outermost run starts anew
    }

    // nested runs share the budget; the error the native function ignores stops the outer run as well
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .steps = budget });
        ml->eftor_ = ml->functions.at("spend");
        check(ml, "ignore", "", run_status::out_of_steps, steps_message);
        BOOST_CHECK(ml->nested_error.find(steps_message) != std::string::npos);
        check(ml, "ignore_only", "", run_status::out_of_steps, steps_message); // no step after the nested run
        check(ml, "nest", "", run_status::out_of_steps, steps_message);
        ml->set_run_limits(run_limits{});
        check(ml, "ignore", "", run_status::ok);
    }

    // runs that nest without end: the reason is seen through all of them, the native stack is safe
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .nested_runs = 8 });
        ml->eftor_ = ml->functions.at("nest");
        check(ml, "nest", "", run_status::too_deep, nested_message);
        // the depth is an ordinary error: the host may handle it
        ml->eftor_ = ml->functions.at("ignore");
        ml->nested_error.clear();
        check(ml, "ignore", "", run_status::ok);
        BOOST_CHECK(ml->nested_error.find(nested_message) != std::string::npos);
        // 64 as a host would have it
        ml->set_run_limits(run_limits{ .steps = 1000000, .call_depth = 1000, .nested_runs = 64 });
        ml->eftor_ = ml->functions.at("nest");
        check(ml, "nest", "", run_status::too_deep, "nested deeper than 64"sv);
        // the depth of the calls goes on in the nested runs
        ml->set_run_limits(run_limits{ .call_depth = 100 });
        check(ml, "nest", "", run_status::too_deep, depth_message);
    }

    // a cancel from another thread
    {
        auto ml = new_model();
        std::thread canceller{ [ml] {
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
            ml->cancel_runs();
        } };
        check(ml, "act", "forever", run_status::cancelled, cancel_message);
        canceller.join();

        // before the start: the next run, only that one
        ml->cancel_runs();
        check(ml, "act", "", run_status::cancelled, cancel_message);
        ml->cancel_runs();
        ml->clear_cancel();
        check(ml, "act", "loop", run_status::ok);

        // too late for the current run: the next one
        ml->on_host_call = [&ml] { ml->cancel_runs(); };
        check(ml, "act", "host", run_status::ok);
        check(ml, "act", "loop", run_status::cancelled, cancel_message);
        // in time
        check(ml, "act", "host loop", run_status::cancelled, cancel_message);

        // in a nested run
        ml->eftor_ = ml->functions.at("act");
        ml->on_host_call = nullptr;
        ml->cancel_runs();
        check(ml, "nest", "", run_status::cancelled, cancel_message);
    }

    // a callable is an entry too, and reports by the status
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .steps = budget });
        if (!image) {
            ml->load_code("extern var c0: callable; fn spin()->() { while true {} } c0 = spin as ()->();"sv);
            smart_blob r = ml->callable_.as<callable_t>().value->invoke({});
            BOOST_CHECK(r->type == blob_type::error);
            BOOST_CHECK(annium::language::last_run_status() == run_status::out_of_steps);
        }
        check(ml, "act", "loop", run_status::ok);
    }

    // several threads: each run has its own budget; a cancel stops them all
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .steps = budget });
        std::atomic<int> failures = 0;
        std::vector<std::thread> threads;
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&, t] {
                for (int i = 0; i < 20; ++i) {
                    bool endless = (t + i) % 2;
                    run(ml, "act", endless ? "forever" : "loop");
                    if (annium::language::last_run_status() != (endless ? run_status::out_of_steps : run_status::ok)) ++failures;
                }
            });
        }
        for (auto& t : threads) t.join();
        BOOST_CHECK_EQUAL(failures.load(), 0);

        ml->set_run_limits(run_limits{});
        threads.clear();
        std::atomic<int> started = 0, cancelled = 0;
        ml->on_host_call = [&started] { ++started; while (started < 4) std::this_thread::yield(); };
        for (int t = 0; t < 4; ++t) {
            threads.emplace_back([&] {
                run(ml, "host_forever", "");
                if (annium::language::last_run_status() == run_status::cancelled) ++cancelled;
            });
        }
        while (started < 4) std::this_thread::yield();
        ml->cancel_runs();
        for (auto& t : threads) t.join();
        BOOST_CHECK_EQUAL(cancelled.load(), 4);
        check(ml, "act", "loop", run_status::ok);
    }

    // fibers of one thread: a run in a native function's fiber isn't taken for a part of the one suspended there
    {
        auto ml = new_model();
        ml->set_run_limits(run_limits{ .steps = budget, .nested_runs = 1 });
        std::string other;
        run_status other_status = run_status::ok;
        bool inside = false;
        ml->on_host_call = [&] {
            if (std::exchange(inside, true)) return;
            sonia::fibers::fiber f{ [&] {
                other = run(ml, "act", "forever");
                other_status = annium::language::last_run_status();
            } };
            f.join();
        };
        check(ml, "act", "host loop", run_status::ok);
        BOOST_CHECK(other_status == run_status::out_of_steps);
        BOOST_CHECK_MESSAGE(other.find(steps_message) != std::string::npos, other);
    }
}

// the limits of a load: `consteval` and the main code
void annium_load_limits_test()
{
    using annium::run_status;
    auto check = [](string_view code, run_status expected, string_view message, annium::run_limits limits, bool cancel = false) {
        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        ml->set_run_limits(limits);
        if (cancel) ml->cancel_runs();
        std::string what;
        run_status status = run_status::ok;
        try {
            ml->load_code(code);
        } catch (annium::run_stopped_error const& e) {
            status = e.status();
            what = e.what();
        } catch (std::exception const& e) {
            status = run_status::error;
            what = e.what();
        }
        BOOST_CHECK_MESSAGE(status == expected && what.find(message) != std::string::npos,
            code << ": the status " << (int)status << " (expected " << (int)expected << "), " << what);
        BOOST_CHECK(annium::language::last_run_status() == expected);
        ml->output.str({});
        ml->load_code("print(\"alive\");"sv);
        BOOST_CHECK_EQUAL("alive"sv, ml->output.str());
        BOOST_CHECK(annium::language::last_run_status() == run_status::ok);
    };
    annium::run_limits const limits{ .steps = 5000, .call_depth = 100 };
    check("while true {}"sv, run_status::out_of_steps, "more than 5000 steps"sv, limits);
    check("fn f()->() { while true {} } f();"sv, run_status::out_of_steps, "more than 5000 steps"sv, limits); // f isn't empty
    check("fn f($n: runtime integer)->integer { return 1 + f($n + 1); } let r = f(0);"sv, run_status::too_deep, "deeper than 100"sv, limits);
    check("fn f($n: runtime integer)->integer { while true {} return $n; }\nlet r = consteval f(runtime_cast(1));"sv,
        run_status::out_of_steps, "more than 5000 steps"sv, limits);
    check("fn f($n: runtime integer)->integer { while true {} return $n; }\nlet r = consteval f(runtime_cast(1));"sv,
        run_status::out_of_steps, "at 2:9"sv, limits); // the place of the `consteval`
    check("fn f($n: runtime integer)->integer { return 1 + f($n + 1); } let r = consteval f(runtime_cast(1));"sv,
        run_status::too_deep, "deeper than 100"sv, limits);
    // a load has one budget: neither half spends it
    static constexpr string_view half = "fn f($n: runtime integer)->integer { let i: integer = runtime_cast(0); while i < $n { i = i + 1; } return i; }\n"
        "let r = consteval f(runtime_cast(3000));"sv;
    check(half, run_status::ok, ""sv, limits);
    check(std::string{ half } + " let q = f(3000);", run_status::out_of_steps, "more than 5000 steps"sv, limits);
    check("print(\"x\");"sv, run_status::cancelled, "the run is cancelled"sv, {}, true);
    check("let r = no_such_name;"sv, run_status::error, "no_such_name"sv, limits);
}

void annium_suite_test()
{
    try {
#ifdef BOOST_WINDOWS
    system("cls");
#endif

    //_CrtSetAllocHook(AllocHook);
    //_CrtSetBreakAlloc(10282);

    scoped_services ss{ "base-path=" TEST_FOLDER "/" };
    std::stringstream cfgss;
    get_configuration(cfgss);

    sonia::services::load_configuration(cfgss);

    char const* path = std::getenv("TESTS_HOME");
    fs::path suitedir{ (path ? fs::path(path) : fs::path("..\\..\\tests")) / "test-suite" };
    fs::path suitefile = suitedir / "annium_suite.json";

    std::string suite_text;
    std::ifstream file(suitefile.string().c_str());
    std::copy(std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>(), std::back_inserter(suite_text));

    parsers::json::model model;

    parsers::parse<
        parsers::json::light_lexertl_lexer,
        parsers::json::parser
    >(model, suite_text.c_str(), suite_text.c_str() + suite_text.size());
    
    json_value res = model.detach_result();
    auto testspan = res.get_array();
    fs::path imagedir{ TEST_FOLDER };
    fs::create_directories(imagedir);
    size_t test_index = 0;
    for (json_value const& test_descr : testspan) {
        json_object test_obj = test_descr.get_object();
        auto filename = test_obj["src"]->get_u8string();
        fs::path srcpath = suitedir / filename;

        // "requires": features of the build the test needs; skipped without them
        bool skip = false;
        if (json_value* reqobj = test_obj["requires"]; reqobj) {
            for (json_value const& req : reqobj->get_array()) {
#ifdef ANNIUM_WITH_ICU
                bool has = req.get_string() == "icu"sv;
#else
                bool has = false;
#endif
                skip = skip || !has;
            }
        }
        if (skip) {
            GLOBAL_LOG_INFO() << srcpath.string() << ": skipped, the build lacks a feature of \"requires\"\n";
            ++test_index;
            continue;
        }
        GLOBAL_LOG_INFO() << srcpath.string() << "\n";

        small_vector<string_view, 16> args;
        if (json_value* argsobj = test_obj["arguments"]; argsobj) {
            for (json_value const& arg : argsobj->get_array()) {
                args.emplace_back(arg.get_string());
            }
        }
        auto expected_output = test_obj["output"]->get_string();

        auto ml = std::make_shared<final_view_model<annium_test_model>>();
        ml->load(srcpath, args);

        BOOST_CHECK_EQUAL(expected_output, ml->output.str());

        // the same program through a precompiled image must behave the same (images take no arguments)
        if (args.empty()) {
            fs::path imagepath = imagedir / ("test_" + std::to_string(test_index) + std::string{ annium::image_file_extension });
            GLOBAL_LOG_INFO() << "image: " << imagepath.string() << "\n";

            auto builder = std::make_shared<final_view_model<annium_test_model>>();
            builder->build_image(srcpath, imagepath);

            auto il = std::make_shared<final_view_model<annium_test_model>>();
            il->load_image(imagepath);

            BOOST_CHECK_EQUAL(expected_output, il->output.str());
        }
        ++test_index;
    }

    // these need the services above
    annium_reload_test();
    annium_error_test();
    annium_run_limits_test(false);
    annium_run_limits_test(true);
    annium_load_limits_test();

    } catch (std::exception const&) {
        std::cout << "Exception: \n" << boost::current_exception_diagnostic_information() << "\n";
        BOOST_CHECK(false);
    }
}

void annium_test_registrar()
{
    register_test(BOOST_TEST_CASE(&annium_suite_test));
}

#ifdef AUTO_TEST_REGISTRATION
AUTOTEST(annium_test_registrar)
#endif
