cmake_minimum_required(VERSION 3.16)

project(annium-lang VERSION 0.1.0 LANGUAGES CXX ASM)

if (NOT DEFINED PROJECT_HOME)
    set (PROJECT_HOME ${CMAKE_CURRENT_SOURCE_DIR})
endif()
set (MODULES ${CMAKE_CURRENT_SOURCE_DIR}/modules)
set (THIRD_PARTY ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

# Set C++ standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Debug information option
option(ENABLE_DEBUG_INFO "Enable debug information for GCC builds" OFF)

option(VALGRIND_BUILD "Build with Valgrind compatibility" OFF)

# Build annium_tests only when annium-lang is the top-level project; when it is pulled in as a
# subproject the tests are not needed and
# their extra Boost dependencies may not be available.
if (CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_annium_tests_default ON)
else()
    set(_annium_tests_default OFF)
endif()
option(ANNIUM_BUILD_TESTS "Build annium_tests" ${_annium_tests_default})

# std's encode/decode of any encoding ICU knows (src/annium/library/annium_std.cpp, dataforge's ICU quarks); without it
# UTF-8, UTF-16 and UTF-32 only. ICU comes from the otok output when it has one (otok::ICU), else find_package(ICU).
option(ANNIUM_WITH_ICU "std's encode/decode through ICU" OFF)

# Set output directories. Skip this for the iOS toolchain (projects/ios/ios.toolchain.cmake
# sets BUILD_IOS): Xcode is a multi-config generator there that already splits products by
# $(CONFIGURATION)-$(EFFECTIVE_PLATFORM_NAME) (e.g. Release-iphoneos vs
# Release-iphonesimulator); pinning a fixed path here collapses that and device/simulator
# builds silently overwrite each other's .a in the same directory. Other (e.g. plain macOS)
# builds still want the fixed path, so don't gate this on APPLE in general.
if (NOT BUILD_IOS)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
endif()

# Find required packages
# An otok output given by the including build (-DOTOK_DIR: PotoHEX's native tests, projects/Common.cmake there): Boost is
# its products, as Boost::<component> interface targets over otok::Boost<Component> (otok-config.cmake, CMake 3.28+).
if (DEFINED OTOK_DIR AND NOT TARGET otok::Boost)
    find_package(Otok CONFIG REQUIRED PATHS ${OTOK_DIR} NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH)
endif()
if (TARGET otok::Boost)
    set(Boost_FOUND TRUE)
    get_target_property(Boost_INCLUDE_DIRS otok::Boost INTERFACE_INCLUDE_DIRECTORIES)
    set(Boost_INCLUDE_DIR "${Boost_INCLUDE_DIRS}")
    foreach (_annium_boost_pair headers:Boost context:BoostContext log:BoostLog log_setup:BoostLog
             program_options:BoostProgramOptions serialization:BoostSerialization thread:BoostThread
             filesystem:BoostFilesystem system:Boost)
        string(REPLACE ":" ";" _annium_boost_pair "${_annium_boost_pair}")
        list(GET _annium_boost_pair 0 _annium_boost_comp)
        list(GET _annium_boost_pair 1 _annium_boost_product)
        if (TARGET otok::${_annium_boost_product} AND NOT TARGET Boost::${_annium_boost_comp})
            add_library(Boost::${_annium_boost_comp} INTERFACE IMPORTED)
            set_property(TARGET Boost::${_annium_boost_comp} PROPERTY INTERFACE_LINK_LIBRARIES otok::${_annium_boost_product})
        endif()
    endforeach()
elseif (DEFINED ENV{BOOST_INCLUDE})
    # ENV{BOOST_INCLUDE} points at a vendored Boost checkout (e.g. the iOS pods build) that has
    # no compiled libraries for the components below and no BoostConfig.cmake - go straight to
    # the headers instead of find_package(), which would otherwise fail (or warn) trying to
    # locate them.
    set(Boost_INCLUDE_DIR "$ENV{BOOST_INCLUDE}")
    set(Boost_INCLUDE_DIRS "$ENV{BOOST_INCLUDE}")
    set(Boost_FOUND TRUE)
    # find_package(Boost) would normally create these Boost::<component> imported targets;
    # since it never runs here, stub them out as header-only INTERFACE targets so
    # target_link_libraries(... Boost::xxx ...) in annium/annium_tests/tests still resolves.
    foreach (_annium_boost_comp headers context log log_setup program_options serialization thread unit_test_framework system filesystem)
        if (NOT TARGET Boost::${_annium_boost_comp})
            add_library(Boost::${_annium_boost_comp} INTERFACE IMPORTED)
            target_include_directories(Boost::${_annium_boost_comp} INTERFACE "$ENV{BOOST_INCLUDE}")
        endif()
    endforeach()
else()
    find_package(Boost REQUIRED COMPONENTS context log log_setup program_options serialization thread unit_test_framework)
    if (NOT TARGET Boost::headers)
        add_library(Boost::headers INTERFACE IMPORTED)
        target_include_directories(Boost::headers INTERFACE "${Boost_INCLUDE_DIRS}")
    endif()
endif()
#find_package(PkgConfig REQUIRED)

# Compiler-specific options
if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # GCC specific flags
    if(ENABLE_DEBUG_INFO)
        add_compile_options(-g3 -O0 -fno-omit-frame-pointer)
        message(STATUS "Debug information enabled for GCC build")
    else()
        # Default optimization for release builds
        if(NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
            add_compile_options(-O2)
        endif()
    endif()
    
    # Additional GCC flags for better debugging experience
    if(ENABLE_DEBUG_INFO)
        add_compile_options(-ggdb -fno-inline -fno-optimize-sibling-calls)
        add_link_options(-rdynamic)
    endif()
endif()

if(VALGRIND_BUILD AND UNIX AND NOT APPLE)
    find_program(VALGRIND_EXECUTABLE 
        NAMES valgrind
        PATHS /usr/bin /usr/local/bin /opt/local/bin
        DOC "Valgrind executable")

    find_path(VALGRIND_INCLUDE_DIR 
        NAMES valgrind.h
        PATHS 
            /usr/include/valgrind
            /usr/local/include/valgrind
            /opt/local/include/valgrind
        PATH_SUFFIXES valgrind)
    
    if(VALGRIND_EXECUTABLE AND VALGRIND_INCLUDE_DIR)
        message(STATUS "Valgrind found: ${VALGRIND_EXECUTABLE}")
        message(STATUS "Valgrind headers: ${VALGRIND_INCLUDE_DIR}")
    
        add_compile_definitions(BOOST_USE_VALGRIND)
        add_compile_definitions(BOOST_CONTEXT_USE_MAP_STACK)
        include_directories(${VALGRIND_INCLUDE_DIR})
    
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            add_compile_options(-fno-omit-frame-pointer)
            add_compile_options(-fno-inline-functions-called-once)
            add_compile_options(-fno-inline-small-functions)
            add_compile_options(-fstack-protector)
        endif()
    else()
        message(WARNING "Valgrind not found properly:")
        message(WARNING "  Executable: ${VALGRIND_EXECUTABLE}")
        message(WARNING "  Headers: ${VALGRIND_INCLUDE_DIR}")
        message(FATAL_ERROR "Valgrind compatibility build requested but Valgrind not found")
    endif()

elseif(VALGRIND_BUILD)
    message(FATAL_ERROR "Valgrind compatibility build is only supported on Linux")
endif()

add_compile_definitions(SONIA_PRIME_STATIC SONIA_NO_PRIME_BUNDLE AUTO_TEST_REGISTRATION)

# Platform-specific definitions
if(WIN32)
    add_compile_definitions(BOOST_NO_USER_CONFIG BOOST_ALL_DYN_LINK BOOST_STACKTRACE_LINK)
elseif(APPLE)
    add_compile_definitions(BOOST_STACKTRACE_GNU_SOURCE_NOT_REQUIRED)
endif()

set (COMMON_INCLUDE)
# sonia-prime, from the first of:
#   - the modules of the including build (PotoHEX: PROJECT_HOME/modules/sonia-prime);
#   - a checkout given as SONIA_HOME (-D or the environment), whose sources annium_tests compiles itself;
#   - the products of an otok output (OTOK_DIR above): SoniaPrime (headers), SoniaPrimeCore, SoniaPrimeTests and
#     SoniaPrimeTestsMain (annium_tests).
# The target `sonia-prime-headers` gives annium its headers; a target of that name of the including build is taken as
# it is.
if (NOT DEFINED SONIA_HOME AND EXISTS ${PROJECT_HOME}/modules/sonia-prime/sonia)
    set (SONIA_HOME ${PROJECT_HOME}/modules/sonia-prime)
endif()
if (NOT DEFINED SONIA_HOME AND DEFINED ENV{SONIA_HOME})
    set (SONIA_HOME $ENV{SONIA_HOME})
endif()
if (NOT TARGET sonia-prime-headers)
    add_library(sonia-prime-headers INTERFACE)
    if (DEFINED SONIA_HOME)
        target_include_directories(sonia-prime-headers INTERFACE ${SONIA_HOME})
    elseif (TARGET otok::SoniaPrime)
        target_link_libraries(sonia-prime-headers INTERFACE otok::SoniaPrime)
    else()
        message(FATAL_ERROR "annium-lang: no sonia-prime: give an otok output with it (-DOTOK_DIR=<dir>, otok.toml) or a "
            "checkout (-DSONIA_HOME=<dir>)")
    endif()
endif()
set (ANNIUM_HOME ${CMAKE_CURRENT_SOURCE_DIR})

# numetron and dataforge, as the targets `numetron` and `dataforge` the projects link, from the first of:
#   - the modules of the including build (PotoHEX, the recipe of efs-core: PROJECT_HOME/modules/numetron, dataforge);
#   - checkouts given as NUMETRON_HOME and DATAFORGE_HOME;
#   - the products Numetron and DataForge of an otok output (OTOK_DIR above), those of otok.toml's [deps].
# A `numetron` target of the including build is taken as it is.
if (NOT DEFINED NUMETRON_HOME AND EXISTS ${PROJECT_HOME}/modules/numetron/lib)
    set (NUMETRON_HOME ${PROJECT_HOME}/modules/numetron)
endif()
if (NOT DEFINED DATAFORGE_HOME AND EXISTS ${PROJECT_HOME}/modules/dataforge/include)
    set (DATAFORGE_HOME ${PROJECT_HOME}/modules/dataforge)
endif()
if (NOT TARGET numetron)
    if (DEFINED NUMETRON_HOME)
        add_subdirectory(${NUMETRON_HOME}/lib "${CMAKE_CURRENT_BINARY_DIR}/numetron-lib")
        target_include_directories(numetron INTERFACE ${NUMETRON_HOME}/include)
    elseif (TARGET otok::Numetron)
        add_library(numetron INTERFACE)
        target_link_libraries(numetron INTERFACE otok::Numetron)
    else()
        message(FATAL_ERROR "annium-lang: no numetron: give an otok output with it (-DOTOK_DIR=<dir>, otok.toml) or a "
            "checkout (-DNUMETRON_HOME=<dir>)")
    endif()
endif()
if (NOT TARGET dataforge)
    add_library(dataforge INTERFACE)
    if (DEFINED DATAFORGE_HOME)
        target_include_directories(dataforge INTERFACE ${DATAFORGE_HOME}/include)
    elseif (TARGET otok::DataForge)
        target_link_libraries(dataforge INTERFACE otok::DataForge)
    else()
        message(FATAL_ERROR "annium-lang: no dataforge: give an otok output with it (-DOTOK_DIR=<dir>, otok.toml) or a "
            "checkout (-DDATAFORGE_HOME=<dir>)")
    endif()
endif()
# lexertl (lexertl14, header-only: sonia-prime's JSON lexer), as the target `lexertl`, from the first of: a checkout given
# as LEXERTL_HOME; the copy in third_party/ of a sonia-prime that still carries one; the product Lexertl of an otok
# output (OTOK_DIR above).
if (NOT TARGET lexertl)
    if (NOT DEFINED LEXERTL_HOME AND EXISTS ${SONIA_HOME}/third_party/lexertl14/include)
        set (LEXERTL_HOME ${SONIA_HOME}/third_party/lexertl14)
    endif()
    add_library(lexertl INTERFACE)
    if (DEFINED LEXERTL_HOME)
        target_include_directories(lexertl INTERFACE ${LEXERTL_HOME}/include)
    elseif (TARGET otok::Lexertl)
        target_link_libraries(lexertl INTERFACE otok::Lexertl)
    else()
        message(FATAL_ERROR "annium-lang: no lexertl: give an otok output with it (-DOTOK_DIR=<dir>, otok.toml) or a "
            "checkout of lexertl14 (-DLEXERTL_HOME=<dir>)")
    endif()
endif()

add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/projects/cmake/annium)
if (ANNIUM_BUILD_TESTS AND NOT BUILD_IOS)
    add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/projects/cmake/annium_tests)
endif()


# Link Boost libraries to annium
#target_link_libraries(annium PUBLIC
#    Boost::system
#    Boost::filesystem
#    Boost::thread
#)

# Platform-specific linking for annium
#if(WIN32)
#    target_link_libraries(annium PRIVATE ws2_32 wsock32)
#elseif(UNIX)
#    target_link_libraries(annium PRIVATE pthread dl)
#endif()

# Filter sonia sources that exist on current platform


# Enable testing
#enable_testing()
#add_test(NAME annium_tests COMMAND tests)

# Install targets
#install(TARGETS annium tests
#    ARCHIVE DESTINATION lib
#    LIBRARY DESTINATION lib
#    RUNTIME DESTINATION bin
#)

# Install headers
#install(DIRECTORY src/annium/
#    DESTINATION include/annium
#    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
#)

# Display configuration information
message(STATUS "")
message(STATUS "========== Build Configuration ==========")
message(STATUS "Project Name: ${PROJECT_NAME}")
message(STATUS "Version: ${PROJECT_VERSION}")
message(STATUS "C++ Standard: ${CMAKE_CXX_STANDARD}")
message(STATUS "Build Type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Install Prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS "Boost Version: ${Boost_VERSION}")
message(STATUS "Compiler: ${CMAKE_CXX_COMPILER_ID}")
message(STATUS "Debug Info Enabled: ${ENABLE_DEBUG_INFO}")
message(STATUS "Valgrind Build: ${VALGRIND_BUILD}")
message(STATUS "========================================")
message(STATUS "")