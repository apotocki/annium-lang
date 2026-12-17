# annium for otok (build.lua runs it from the recipe's directory, the checkout as ANNIUM_SOURCE): the static library
# annium through annium-lang's own projects/cmake/annium, and in the tool slice the program annium-compile, linked
# with the core of sonia-prime. The headers of the dependencies come from build.lua (OTOK_DEPENDENCY_INCLUDES), their
# defines through the toolchain's flags. The same file in recipe/windows, recipe/linux, recipe/android and
# recipe/apple: keep them identical.
cmake_minimum_required(VERSION 3.25)
project(annium LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if (NOT CMAKE_CXX_STANDARD)
    set(CMAKE_CXX_STANDARD 23)
endif()

set(ANNIUM_HOME ${ANNIUM_SOURCE})
# sonia-prime's headers as its package installs them: sonia/, agnostic/ and applied/ in one directory
set(SONIA_HOME ${SONIA_INCLUDE})
include_directories(${OTOK_DEPENDENCY_INCLUDES})

# the targets annium's project links: sonia-prime's, numetron's, dataforge's and lexertl's headers and defines come
# from the toolchain
add_library(numetron INTERFACE)
add_library(dataforge INTERFACE)
add_library(lexertl INTERFACE)
add_library(sonia-prime-headers INTERFACE)
add_library(Boost::headers INTERFACE IMPORTED)

add_compile_definitions(SONIA_PRIME_STATIC SONIA_NO_PRIME_BUNDLE)
if (MSVC)
    # Boost's libraries are the consumer's to link (the products of its recipe), not auto-linked by name
    add_compile_definitions(BOOST_NO_USER_CONFIG BOOST_ALL_NO_LIB _SILENCE_CXX23_DENORM_DEPRECATION_WARNING
        _SILENCE_CXX23_ALIGNED_STORAGE_DEPRECATION_WARNING)
    add_compile_options(/bigobj /Zc:__cplusplus /Zc:preprocessor)
elseif (APPLE)
    add_compile_definitions(BOOST_STACKTRACE_GNU_SOURCE_NOT_REQUIRED)
endif()

add_subdirectory(${ANNIUM_HOME}/projects/cmake/annium annium)
install(TARGETS annium ARCHIVE DESTINATION lib)

# the tool slice: annium-compile, with the libraries of the dependencies by their paths (build.lua)
if (ANNIUM_COMPILE)
    add_executable(annium-compile ${ANNIUM_HOME}/tools/annium-compile/main.cpp)
    target_include_directories(annium-compile PRIVATE ${ANNIUM_HOME}/src)
    if (CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR (UNIX AND NOT APPLE))
        set(_libraries -Wl,--start-group ${OTOK_DEPENDENCY_LIBRARIES} -Wl,--end-group)
    else()
        set(_libraries ${OTOK_DEPENDENCY_LIBRARIES})
    endif()
    target_link_libraries(annium-compile PRIVATE annium ${_libraries})
    if (WIN32)
        # WaitOnAddress of Boost.Log
        target_link_libraries(annium-compile PRIVATE synchronization)
    elseif (APPLE)
        target_compile_options(annium-compile PRIVATE -fblocks)
    else()
        target_link_libraries(annium-compile PRIVATE pthread dl rt)
    endif()
    install(TARGETS annium-compile RUNTIME DESTINATION bin)
endif()
