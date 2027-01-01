# Install headers and archives in the SDK sysroot before CMake searches for them.
get_filename_component(EMSCRIPTEN_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
option(CATA_EXPERIMENTAL_BROWSER_PTHREADS "Build the experimental development browser player with pthreads" OFF)
set(cata_sqlite_port sqlite3)
if (CATA_EXPERIMENTAL_BROWSER_PTHREADS)
    if (NOT CATA_DEVELOPMENT_BUILD OR TESTS)
        message(FATAL_ERROR "Use the wasm-pthreads preset for the experimental browser player")
    endif()
    set(cata_sqlite_port sqlite3-mt)
    add_compile_options(-pthread)
    add_link_options(-pthread)
endif()
execute_process(
    COMMAND "${EMSCRIPTEN_BIN_DIR}/embuilder" build zlib ${cata_sqlite_port} freetype-legacysjlj
    COMMAND_ERROR_IS_FATAL ANY
)
if (CATA_EXPERIMENTAL_BROWSER_PTHREADS)
    find_library(CATA_WASM_SQLITE_THREADS NAMES sqlite3-mt REQUIRED)
    set(SQLite3_LIBRARY "${CATA_WASM_SQLITE_THREADS}")
endif()

# FreeType's setjmp/longjmp must use the same exception mechanism as the game.
find_library(CATA_WASM_FREETYPE NAMES freetype-legacysjlj REQUIRED)
set(FREETYPE_LIBRARY_RELEASE "${CATA_WASM_FREETYPE}")
set(BUILD_SHARED_LIBS OFF)
add_compile_options(
    "$<$<COMPILE_LANGUAGE:CXX>:-fwasm-exceptions>"
    "$<$<COMPILE_LANGUAGE:C>:-sSUPPORT_LONGJMP=wasm>"
)

function(cata_web_package name)
    set(web_dir "${CMAKE_BINARY_DIR}/web")
    file(MAKE_DIRECTORY "${web_dir}")
    set(package_inputs)
    foreach(mapping IN LISTS ARGN)
        string(REGEX REPLACE "@.*$" "" source_dir "${mapping}")
        file(GLOB_RECURSE inputs CONFIGURE_DEPENDS LIST_DIRECTORIES FALSE "${source_dir}/*")
        list(APPEND package_inputs ${inputs})
    endforeach()
    # Markdown and dotfiles are not runtime content. Match the file packager exclusions.
    list(FILTER package_inputs EXCLUDE REGEX "(\\.md$|/\\.[^/]+)")
    # The SDK sorts the packaged bytes by virtual path; sort the dependency manifest too.
    list(SORT package_inputs)
    # A removed file disappears from DEPENDS, so also track the complete input list.
    string(REPLACE ";" "\n" manifest "${package_inputs}")
    set(manifest_file "${CMAKE_BINARY_DIR}/${name}.inputs")
    file(GENERATE OUTPUT "${manifest_file}" CONTENT "${manifest}\n")
    set(packager "${EMSCRIPTEN_BIN_DIR}/tools/file_packager.py")
    set(package_command "${Python3_EXECUTABLE}" "${packager}" "${name}.data"
        --preload ${ARGN} "--js-output=${name}.js" --no-node --exclude "*.md" "*/.*")
    set(package_tools "${packager}")
    if (NOT CATA_DEVELOPMENT_BUILD AND NOT name STREQUAL "cataclysm-test-assets")
        find_program(OXIPNG_EXECUTABLE NAMES oxipng REQUIRED)
        set(package_script "${CMAKE_SOURCE_DIR}/build-scripts/package-release-assets.py")
        set(package_command "${Python3_EXECUTABLE}" "${package_script}" "${packager}"
            "${OXIPNG_EXECUTABLE}" "${name}" ${ARGN})
        list(APPEND package_tools "${package_script}" "${OXIPNG_EXECUTABLE}")
    endif()
    add_custom_command(
        OUTPUT "${web_dir}/${name}.data" "${web_dir}/${name}.js"
        COMMAND "${CMAKE_COMMAND}" -E time ${package_command}
        DEPENDS ${package_tools} "${manifest_file}" ${package_inputs}
        WORKING_DIRECTORY "${web_dir}"
        COMMENT "Packaging ${name}"
        VERBATIM)
    add_custom_target(${name} DEPENDS "${web_dir}/${name}.data" "${web_dir}/${name}.js")
endfunction()

function(cata_add_overmap_planning_benchmark)
    set(web_dir "${CMAKE_BINARY_DIR}/web/overmap-planning")
    set(page_dir "${CMAKE_SOURCE_DIR}/build-data/web/overmap-planning")
    file(MAKE_DIRECTORY "${web_dir}")
    set(target cataclysm-overmap-noise)
    add_executable(${target} EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/src/platform/overmap_planning_benchmark.cpp"
        "${CMAKE_SOURCE_DIR}/src/overmap/overmap_noise.cpp"
        "${CMAKE_SOURCE_DIR}/src/math/simplexnoise.cpp")
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/src")
    target_compile_options(${target} PRIVATE -O2)
    target_link_options(${target} PRIVATE -O2 --no-entry -fwasm-exceptions
        -sENVIRONMENT=web,worker -sMODULARIZE=1 -sEXPORT_ES6=1 -sFILESYSTEM=0
        -sEXPORTED_RUNTIME_METHODS=HEAPF32)
    set_target_properties(${target} PROPERTIES
        OUTPUT_NAME "noise-kernel"
        SUFFIX ".mjs"
        RUNTIME_OUTPUT_DIRECTORY "${web_dir}")
    add_custom_target(overmap-planning-benchmark
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${page_dir}/index.html" "${page_dir}/benchmark.mjs"
            "${page_dir}/worker.mjs" "${page_dir}/sampler.mjs" "${web_dir}"
        DEPENDS ${target}
        VERBATIM)
endfunction()

function(cata_configure_web_target target)
    set(web_dir "${CMAKE_BINARY_DIR}/web")
    get_target_property(is_test_runner ${target} CATA_WASM_TEST_RUNNER)
    if (is_test_runner)
        set(shell "${CMAKE_SOURCE_DIR}/build-data/web/test_shell.html")
    else()
        set(shell "${CMAKE_SOURCE_DIR}/build-data/web/shell.html")
        set(art "${CMAKE_SOURCE_DIR}/build-data/web/dusk.js")
        # The same shell serves the site root and the direct player URL.
        set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${art}")
        add_custom_command(TARGET ${target} POST_BUILD
            BYPRODUCTS "${web_dir}/index.html" "${web_dir}/dusk.js"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "$<TARGET_FILE:${target}>" "${web_dir}/index.html"
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${art}" "${web_dir}/dusk.js"
            VERBATIM)
    endif()
    set(storage "${CMAKE_SOURCE_DIR}/build-data/web/storage.js")
    if (NOT TARGET cataclysm-data)
        set(layout "${CMAKE_SOURCE_DIR}/build-data/web/assets.json")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${layout}")
        file(READ "${layout}" asset_layout)
        foreach(package IN ITEMS data graphics)
            string(JSON mount_count LENGTH "${asset_layout}" mounts ${package})
            math(EXPR last_mount "${mount_count} - 1")
            set(mounts)
            foreach(index RANGE ${last_mount})
                string(JSON mount GET "${asset_layout}" mounts ${package} ${index})
                list(APPEND mounts "${CMAKE_SOURCE_DIR}/${mount}")
            endforeach()
            cata_web_package(cataclysm-${package} ${mounts})
        endforeach()
    endif()
    add_dependencies(${target} cataclysm-data cataclysm-graphics)
    set(test_exit_runtime)
    if (is_test_runner)
        set(test_exit_runtime -sEXIT_RUNTIME=1)
        cata_web_package(cataclysm-test-assets
            "${CMAKE_SOURCE_DIR}/tests/data/TEST_DATA@/tests/data/TEST_DATA"
            "${CMAKE_SOURCE_DIR}/tests/data/tilesets@/tests/data/tilesets")
        add_dependencies(${target} cataclysm-test-assets)
    endif()

    set_target_properties(${target} PROPERTIES
        SUFFIX ".html"
        RUNTIME_OUTPUT_DIRECTORY "${web_dir}"
    )
    set_property(TARGET ${target} APPEND PROPERTY LINK_DEPENDS "${shell}" "${storage}")
    set(link_optimization "-O1")
    if (CATA_DEVELOPMENT_BUILD)
        set(link_optimization "-O${CATA_DEV_WASM_LINK_OPT}")
    endif ()
    set(web_environment web)
    if (CATA_EXPERIMENTAL_BROWSER_PTHREADS)
        set(web_environment web,worker)
        # Prestart exactly the number of workers the harness requests. The game
        # can synchronously join work after startup, so it needs ready workers.
        target_link_options(${target} PRIVATE
            -sPTHREAD_POOL_SIZE_STRICT=2
            "-sPTHREAD_POOL_SIZE=((n)=>[1,2,4].includes(n)?n:0)(Number(new URLSearchParams(location.search).get('workers')))")
    endif()
    target_link_options(${target} PRIVATE
        "${link_optimization}"
        -fwasm-exceptions
        # SDL_Delay yields to the browser during the game's blocking input waits.
        -sJSPI
        -sSTACK_SIZE=2097152
        -sALLOW_MEMORY_GROWTH=1
        "-sENVIRONMENT=${web_environment}"
        ${test_exit_runtime}
        -lidbfs.js
        -sFORCE_FILESYSTEM
        "-sEXPORTED_RUNTIME_METHODS=FS_createPath,FS_createDataFile,addRunDependency,removeRunDependency"
        "SHELL:--pre-js '${storage}'"
        "SHELL:--shell-file '${shell}'"
    )
endfunction()
