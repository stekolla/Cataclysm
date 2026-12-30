# Install headers and archives in the SDK sysroot before CMake searches for them.
get_filename_component(EMSCRIPTEN_BIN_DIR "${CMAKE_C_COMPILER}" DIRECTORY)
execute_process(
    COMMAND "${EMSCRIPTEN_BIN_DIR}/embuilder" build zlib sqlite3 freetype-legacysjlj
    COMMAND_ERROR_IS_FATAL ANY
)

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
    # A removed file disappears from DEPENDS, so also track the complete input list.
    string(REPLACE ";" "\n" manifest "${package_inputs}")
    set(manifest_file "${CMAKE_BINARY_DIR}/${name}.inputs")
    file(GENERATE OUTPUT "${manifest_file}" CONTENT "${manifest}\n")
    set(packager "${EMSCRIPTEN_BIN_DIR}/tools/file_packager.py")
    add_custom_command(
        OUTPUT "${web_dir}/${name}.data" "${web_dir}/${name}.js"
        COMMAND "${CMAKE_COMMAND}" -E time "${Python3_EXECUTABLE}" "${packager}"
            "${name}.data" --preload ${ARGN} "--js-output=${name}.js" --no-node
            --exclude "*.md" "*/.*"
        DEPENDS "${packager}" "${manifest_file}" ${package_inputs}
        WORKING_DIRECTORY "${web_dir}"
        COMMENT "Packaging ${name}"
        VERBATIM)
    add_custom_target(${name} DEPENDS "${web_dir}/${name}.data" "${web_dir}/${name}.js")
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
    if (NOT TARGET cataclysm-assets)
        set(layout "${CMAKE_SOURCE_DIR}/build-data/web/assets.json")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${layout}")
        file(READ "${layout}" asset_layout)
        string(JSON mount_count LENGTH "${asset_layout}" mounts)
        math(EXPR last_mount "${mount_count} - 1")
        set(mounts)
        foreach(index RANGE ${last_mount})
            string(JSON mount GET "${asset_layout}" mounts ${index})
            list(APPEND mounts "${CMAKE_SOURCE_DIR}/${mount}")
        endforeach()
        cata_web_package(cataclysm-assets ${mounts})
    endif()
    add_dependencies(${target} cataclysm-assets)
    set(test_exit_runtime)
    if (is_test_runner)
        set(test_exit_runtime -sEXIT_RUNTIME=1)
        cata_web_package(cataclysm-test-assets
            "${CMAKE_SOURCE_DIR}/tests/data/TEST_DATA@/tests/data/TEST_DATA"
            "${CMAKE_SOURCE_DIR}/gfx/ASCIITileset@/gfx/ASCIITileset"
            "${CMAKE_SOURCE_DIR}/gfx/HitButton_iso@/gfx/HitButton_iso")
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
    target_link_options(${target} PRIVATE
        "${link_optimization}"
        -fwasm-exceptions
        # SDL_Delay yields to the browser during the game's blocking input waits.
        -sJSPI
        -sSTACK_SIZE=2097152
        -sALLOW_MEMORY_GROWTH=1
        -sENVIRONMENT=web
        ${test_exit_runtime}
        -lidbfs.js
        -sFORCE_FILESYSTEM
        "-sEXPORTED_RUNTIME_METHODS=FS_createPath,FS_createDataFile,addRunDependency,removeRunDependency"
        "SHELL:--pre-js '${storage}'"
        "SHELL:--shell-file '${shell}'"
    )
endfunction()
