include_directories(${ANNIUM_HOME}/src)

# Debug/Release specific definitions
add_compile_definitions(AUTO_TEST_REGISTRATION SONIA_NO_PRIME_BUNDLE SONIA_PRIME_STATIC SONIA_NO_NET SONIA_NO_BOOKKEEPER SONIA_NO_TENGER)

set (MODULE_NAME annium_tests)

# sonia-prime's core and the Boost.Test runner of its tests: compiled here from a checkout (SONIA_HOME), else the
# products SoniaPrimeCore, SoniaPrimeTests and SoniaPrimeTestsMain of the otok output
set (SONIA_TESTS_SOURCES
    ${SONIA_HOME}/applied/scoped_services.cpp
    ${SONIA_HOME}/applied/tests_external.cpp
    
    ${SONIA_HOME}/sonia/fibers/algo/algorithm.cpp
    ${SONIA_HOME}/sonia/fibers/algo/round_robin.cpp
    ${SONIA_HOME}/sonia/fibers/barrier.cpp
    ${SONIA_HOME}/sonia/fibers/condition_variable.cpp
    ${SONIA_HOME}/sonia/fibers/context.cpp
    ${SONIA_HOME}/sonia/fibers/context_shared.cpp
    ${SONIA_HOME}/sonia/fibers/default_stack.cpp
    ${SONIA_HOME}/sonia/fibers/fiber.cpp
    ${SONIA_HOME}/sonia/fibers/future.cpp
    ${SONIA_HOME}/sonia/fibers/mutex.cpp
    ${SONIA_HOME}/sonia/fibers/postponer.cpp
    ${SONIA_HOME}/sonia/fibers/scheduler.cpp
    
    ${SONIA_HOME}/sonia/logger/logger.cpp
    
    ${SONIA_HOME}/sonia/utility/invocation/invocable.cpp
    ${SONIA_HOME}/sonia/utility/invocation/invocation.cpp
    ${SONIA_HOME}/sonia/utility/json/json_value.cpp
    ${SONIA_HOME}/sonia/utility/parsers/json/json_model.cpp
    ${SONIA_HOME}/sonia/utility/mvvm/view_model.cpp
    ${SONIA_HOME}/sonia/utility/file_persister.cpp
    ${SONIA_HOME}/sonia/utility/iterators/file_region_iterator.cpp
    ${SONIA_HOME}/sonia/utility/assert_handler.cpp
    
    ${SONIA_HOME}/sonia/services/service_locator.cpp
    ${SONIA_HOME}/sonia/services/services.cpp
    ${SONIA_HOME}/sonia/services/services_host.cpp
    ${SONIA_HOME}/sonia/services/singleton_locator.cpp
    ${SONIA_HOME}/sonia/services/durable_type_registry.cpp
    ${SONIA_HOME}/sonia/services/environment.cpp
    ${SONIA_HOME}/sonia/services/basic_service_factory.cpp
    ${SONIA_HOME}/sonia/services/local_service_registry.cpp
    ${SONIA_HOME}/sonia/services/local_type_registry.cpp
    ${SONIA_HOME}/sonia/services/multimethod_registry.cpp
    #${SONIA_HOME}/sonia/services/prime_bundle.cpp
    
    ${SONIA_HOME}/sonia/sal/posix_sal.cpp
    ${SONIA_HOME}/sonia/sys/posix/posix.cpp
)

# Boost.Test's static library brings a main of its own on Apple (Homebrew's): tests_main.cpp is not linked there
if(NOT APPLE)
    list(APPEND SONIA_TESTS_SOURCES
        ${SONIA_HOME}/applied/tests_main.cpp
    )
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND SONIA_TESTS_SOURCES
        ${SONIA_HOME}/sonia/sys/linux/signals.cpp
        ${SONIA_HOME}/sonia/sys/linux/linux_timer.cpp
        ${SONIA_HOME}/sonia/sys/linux/signals_api.cpp
    )
elseif(APPLE)
    list(APPEND SONIA_TESTS_SOURCES
        ${SONIA_HOME}/sonia/sys/macos/dispatch.cpp
    )
endif()

set (ANNIUM_TESTS_SOURCES ${ANNIUM_HOME}/tests/annium_test.cpp)
if (DEFINED SONIA_HOME)
    list(APPEND ANNIUM_TESTS_SOURCES ${SONIA_TESTS_SOURCES})
endif()

add_executable(${MODULE_NAME} ${ANNIUM_TESTS_SOURCES})

if (NOT DEFINED SONIA_HOME)
    # sonia-prime's package has no tests runner on Apple (its symbols would meet Boost.Test's in an app)
    if (APPLE)
        message(FATAL_ERROR "annium_tests on Apple compiles sonia-prime's tests runner from a checkout: give -DSONIA_HOME=<dir>")
    endif()
    target_link_libraries(${MODULE_NAME} PRIVATE otok::SoniaPrimeCore otok::SoniaPrimeTests otok::SoniaPrimeTestsMain)
endif()

if(APPLE)
    target_compile_options(${MODULE_NAME} PRIVATE -fblocks)
endif()

# Link annium library to tests
target_link_libraries(${MODULE_NAME} PRIVATE annium numetron dataforge lexertl)

# Link Boost libraries to tests
target_link_libraries(${MODULE_NAME} PRIVATE 
    Boost::headers
    Boost::context
    Boost::log
    Boost::log_setup
    Boost::program_options
    Boost::serialization
    Boost::unit_test_framework
)

#target_link_libraries(${MODULE_NAME} PRIVATE
#    Boost::system
#    Boost::filesystem
#    Boost::thread
#)

if(MSVC)
    target_compile_options(${MODULE_NAME} PRIVATE /W3 /MP)
    target_compile_options(${MODULE_NAME} PRIVATE /Zc:__cplusplus)
elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
    target_compile_options(${MODULE_NAME} PRIVATE -Wall -Wextra -pedantic -Wno-missing-field-initializers)
    if (DEFINED SONIA_HOME)
        set_property(SOURCE ${SONIA_HOME}/sonia/sal/posix_sal.cpp APPEND PROPERTY COMPILE_OPTIONS "-Wno-maybe-uninitialized")
    endif()
endif()
