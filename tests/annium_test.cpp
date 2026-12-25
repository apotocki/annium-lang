//  Annium programming language (c) 2025 by Alexander Pototskiy
//  Annium is licensed under the terms of the MIT License.

#define TEST_FOLDER "annium_suite_test"

#include "sonia/config.hpp"

#include <fstream>
#include <iterator>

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

    static void do_registration(registrar_type& mr)
    {
        mr.register_property("eftor",
            [](annium_test_model const& self) -> blob_result {
                return smart_blob{ self.eftor_ }.detach();
            },
            [](annium_test_model& self, blob_result const& val) {
                self.eftor_ = val;
            }
        );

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
