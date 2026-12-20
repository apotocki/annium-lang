-- annium through the recipe's CMakeLists.txt (from the recipe's directory, with the checkout as ANNIUM_SOURCE): the
-- static library and its headers (src/annium/, src/sonia/mvvm/) in every slice; in the tool slice also the program
-- anniumc, linked with the core of sonia-prime (its product SoniaPrimeCore: sonia-prime without headers-only, on
-- Windows with sonia-prime-lib)
-- and every library of Boost and numetron. The same file in recipe/windows, recipe/linux, recipe/android and
-- recipe/apple: keep them identical.

local header_patterns = { "annium/**/*.hpp", "annium/**/*.ipp", "sonia/mvvm/*.hpp" }

local function sorted_libraries(dep)
    local paths = {}
    for _, path in pairs(dep.libraries) do table.insert(paths, path) end
    table.sort(paths)
    return paths
end

function build(slice, options, deps)
    local includes = {}
    for _, name in ipairs({ "sonia-prime", "boost", "numetron", "dataforge", "lexertl" }) do table.insert(includes, deps[name].include) end

    local libraries = {}
    if slice.is_tool then
        local core = deps["sonia-prime"].libraries["sonia-prime"]
        if not core then
            error("annium: anniumc links the core of sonia-prime: build it without headers-only for the tools")
        end
        table.insert(libraries, core)
        -- the rest of the core on Windows (sonia-prime's CMakeLists.txt); a sonia-prime of before has none
        local lib = deps["sonia-prime"].libraries["sonia-prime-lib"]
        if lib then table.insert(libraries, lib) end
        for _, name in ipairs({ "numetron", "boost" }) do
            for _, path in ipairs(sorted_libraries(deps[name])) do table.insert(libraries, path) end
        end
    end

    otok.cmake{ source = slice.recipe, defines = {
        ANNIUM_SOURCE = slice.source,
        SONIA_INCLUDE = deps["sonia-prime"].include,
        OTOK_DEPENDENCY_INCLUDES = table.concat(includes, ";"),
        OTOK_DEPENDENCY_LIBRARIES = table.concat(libraries, ";"),
        ANNIUM_COMPILE = slice.is_tool,
        ANNIUM_BOOST_DYNAMIC = deps.boost.linkage == "dynamic",
        BISON_EXECUTABLE = slice.toolchains.bison,
        FLEX_EXECUTABLE = slice.toolchains.flex,
        CMAKE_POSITION_INDEPENDENT_CODE = slice.os ~= "windows",
    } }

    local p = slice.prefix
    for _, pattern in ipairs(header_patterns) do
        for _, path in ipairs(otok.glob(pattern, slice.source .. "/src")) do
            otok.copy(path, p .. "/include" .. path:sub(#(slice.source .. "/src") + 1))
        end
    end
    local result = {
        libraries = { annium = otok.glob("lib/annium.lib", p)[1] or otok.glob("lib/libannium.a", p)[1] },
        headers = p .. "/include",
    }
    if slice.is_tool then
        local suffix = slice.os == "windows" and ".exe" or ""
        result.programs = { ["anniumc"] = p .. "/bin/anniumc" .. suffix }
    end
    return result
end
