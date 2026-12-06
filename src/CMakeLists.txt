set(MAIN_CPP ${CMAKE_SOURCE_DIR}/src/main.cpp)
set(MESSAGES_CPP ${CMAKE_SOURCE_DIR}/src/messages.cpp)
set(RESOURCE_RC ${CMAKE_SOURCE_DIR}/src/resource.rc)

file(GLOB_RECURSE CATACLYSM_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.cpp)
list(FILTER CATACLYSM_SOURCES EXCLUDE REGEX "/src/(lua|sol|third-party)/")

list(REMOVE_ITEM CATACLYSM_SOURCES ${MAIN_CPP} ${MESSAGES_CPP})

if (CATA_DEVELOPMENT_BUILD)
    set_property(SOURCE main_menu.cpp APPEND PROPERTY COMPILE_DEFINITIONS CATA_DEVELOPMENT_BUILD)
else ()
    list(REMOVE_ITEM CATACLYSM_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/ui/component_gallery.cpp)
endif ()

if (EMSCRIPTEN AND CATA_DEVELOPMENT_BUILD)
    set_property(SOURCE main_menu.cpp handle_action.cpp npctalk.cpp newcharacter.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS CATA_BROWSER_GAMEPLAY)
else ()
    list(REMOVE_ITEM CATACLYSM_SOURCES
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/browser_gameplay.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/platform/browser_snapshot.cpp)
endif ()

# Lua binding translation units are template-heavy and primarily run at startup;
# compile them with no optimization to reduce build times.
file(GLOB CATALUA_BINDINGS_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_SOURCE_DIR}/src/catalua_bindings*.cpp
    ${CMAKE_SOURCE_DIR}/src/catalua_bindings/*.cpp)
if (MSVC)
    set(CATALUA_BINDINGS_COMPILE_OPTIONS /Od /Ob0)
else ()
    set(CATALUA_BINDINGS_COMPILE_OPTIONS -O0 -g0)
endif ()
foreach (catalua_src IN LISTS CATALUA_BINDINGS_SOURCES)
    set_source_files_properties(${catalua_src} PROPERTIES
        COMPILE_OPTIONS "${CATALUA_BINDINGS_COMPILE_OPTIONS}"
        SKIP_PRECOMPILE_HEADERS ON)
endforeach ()

file(GLOB_RECURSE CATACLYSM_HEADERS CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.h)
list(FILTER CATACLYSM_HEADERS EXCLUDE REGEX "/src/(lua|sol|third-party)/")

add_subdirectory(lua)
if (UNIX AND NOT EMSCRIPTEN)
    target_compile_definitions(liblua PUBLIC LUA_USE_LINUX)
elseif (APPLE)
    target_compile_definitions(liblua PUBLIC LUA_USE_MACOSX)
elseif (WIN32)
    target_compile_definitions(liblua PUBLIC LUA_USE_WINDOWS)
endif()

add_subdirectory(sol)

# Only the version implementation needs the preset-local generated header.
set_source_files_properties(utils/version.cpp PROPERTIES
    INCLUDE_DIRECTORIES "${CMAKE_BINARY_DIR}/generated")

# Function to setup common properties for both tiles and curses targets
function(setup_common_target_properties target_name)
    if (CATA_DEVELOPMENT_BUILD AND NOT CATA_DEV_CXX_OPT STREQUAL "")
        target_compile_options(${target_name} PUBLIC
            "$<$<COMPILE_LANGUAGE:CXX>:-O${CATA_DEV_CXX_OPT};-g0>")
    endif ()

    # Add common libraries
    target_link_libraries(${target_name} PUBLIC ZLIB::ZLIB)
    target_link_libraries(${target_name} PUBLIC SQLite3::SQLite3)

    # Setup threading
    if (CMAKE_USE_PTHREADS_INIT AND NOT EMSCRIPTEN)
        target_compile_options(${target_name} PUBLIC "-pthread")
    endif ()

    if (CMAKE_THREAD_LIBS_INIT AND NOT EMSCRIPTEN)
        target_link_libraries(${target_name} PUBLIC ${CMAKE_THREAD_LIBS_INIT})
    endif ()

    target_compile_definitions(${target_name} PUBLIC LUA)
    if (UNIX AND NOT EMSCRIPTEN)
        target_compile_definitions(${target_name} PUBLIC LUA_USE_LINUX)
    elseif (APPLE)
        target_compile_definitions(${target_name} PUBLIC LUA_USE_MACOSX)
    endif()
    target_link_libraries(${target_name} PUBLIC libsol)

    # Windows-specific libraries
    if (WIN32)
        target_link_libraries(${target_name} PUBLIC gdi32.lib)
        target_link_libraries(${target_name} PUBLIC winmm.lib)
        target_link_libraries(${target_name} PUBLIC imm32.lib)
        target_link_libraries(${target_name} PUBLIC ole32.lib)
        target_link_libraries(${target_name} PUBLIC oleaut32.lib)
        target_link_libraries(${target_name} PUBLIC version.lib)

        if (BACKTRACE)
            target_link_libraries(${target_name} PUBLIC dbghelp.lib)
            if (LIBBACKTRACE)
                target_link_libraries(${target_name} PUBLIC backtrace)
            endif ()
        endif ()
    elseif (APPLE)
        target_link_libraries(${target_name} PUBLIC "-framework CoreFoundation")
    endif ()

    # Backtrace support
    if (LIBBACKTRACE)
        target_link_libraries(${target_name} PUBLIC backtrace)
    endif ()

endfunction()

function(link_sdl_core target_name)
    if (NOT DYNAMIC_LINKING)
        target_link_libraries(${target_name} PUBLIC SDL3::SDL3-static)
    else()
        target_link_libraries(${target_name} PUBLIC SDL3::SDL3)
    endif ()
    target_compile_definitions(${target_name} PUBLIC CATA_SDL)
endfunction()

function(link_sdl_mixer target_name)
    if (NOT DYNAMIC_LINKING)
        target_link_libraries(${target_name} PUBLIC SDL3_mixer::SDL3_mixer-static)
    else()
        target_link_libraries(${target_name} PUBLIC SDL3_mixer::SDL3_mixer)
    endif ()
    target_compile_definitions(${target_name} PUBLIC SDL_SOUND)
endfunction()

# Build tiles version if requested
if (TILES)
    add_library(
            cataclysm-tiles-common OBJECT
            ${CATACLYSM_SOURCES}
            ${CATACLYSM_HEADERS})
    target_include_directories(cataclysm-tiles-common INTERFACE ${CMAKE_SOURCE_DIR}/src)

    if (EMSCRIPTEN AND CATA_DEVELOPMENT_BUILD AND CATA_USE_PCH)
        target_precompile_headers(cataclysm-tiles-common PRIVATE
            "$<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/pch.h>")
    endif ()

    if (WIN32)
        add_definitions(-DUSE_WINMAIN)
        add_executable(
                cataclysm-tiles WIN32
                ${MAIN_CPP}
                ${MESSAGES_CPP}
                ${RESOURCE_RC})
    else ()
        add_executable(cataclysm-tiles
                ${MAIN_CPP}
                ${MESSAGES_CPP})
    endif ()

    setup_common_target_properties(cataclysm-tiles-common)

    # Tiles-specific setup
    target_compile_definitions(cataclysm-tiles-common PUBLIC TILES)
    link_sdl_core(cataclysm-tiles-common)
    if (DYNAMIC_ATLAS)
        target_compile_definitions(cataclysm-tiles-common PUBLIC DYNAMIC_ATLAS)
    endif()
    target_link_libraries(cataclysm-tiles PRIVATE cataclysm-tiles-common)
    if (EMSCRIPTEN)
        cata_configure_web_target(cataclysm-tiles)
    endif ()

    # Windows specific tiles libraries
    if (WIN32)
        target_link_libraries(cataclysm-tiles-common PUBLIC setupapi.lib)
        if (SOUND)
            target_link_libraries(cataclysm-tiles-common PUBLIC shlwapi.lib)
        endif()
    endif()

    if (NOT DYNAMIC_LINKING)
        target_link_libraries(cataclysm-tiles-common PUBLIC
            SDL3_image::SDL3_image-static
            SDL3_ttf::SDL3_ttf-static
        )
    else()
        target_link_libraries(cataclysm-tiles-common PUBLIC
            SDL3_image::SDL3_image
            SDL3_ttf::SDL3_ttf
        )
    endif ()

    if (SOUND)
        link_sdl_mixer(cataclysm-tiles-common)
    endif ()

    set_target_properties(cataclysm-tiles PROPERTIES VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    if (COMMAND cata_copy_windows_lavapipe_runtime)
        cata_copy_windows_lavapipe_runtime(cataclysm-tiles)
    endif()

    if (CATA_SHADERS)
        add_dependencies(cataclysm-tiles-common cata_shaders)
    endif ()
endif ()

# Build curses version if requested
if (CURSES)
    add_library(cataclysm-common OBJECT
            ${CATACLYSM_SOURCES}
            ${CATACLYSM_HEADERS})
    target_include_directories(cataclysm-common INTERFACE ${CMAKE_SOURCE_DIR}/src)

    if (NOT CATA_TESTS_ONLY)
        if (WIN32)
            add_executable(cataclysm
                    ${MAIN_CPP}
                    ${MESSAGES_CPP}
                    ${RESOURCE_RC})
        else ()
            add_executable(cataclysm
                    ${MAIN_CPP}
                    ${MESSAGES_CPP})
        endif ()
    endif ()

    setup_common_target_properties(cataclysm-common)

    # Curses-specific setup
    target_include_directories(cataclysm-common PUBLIC ${CURSES_INCLUDE_DIR})
    target_link_libraries(cataclysm-common PUBLIC ${CURSES_LIBRARIES})
    if (CATA_SDL)
        link_sdl_core(cataclysm-common)
    endif()
    if (SOUND)
        link_sdl_mixer(cataclysm-common)
    endif()
    if (NOT CATA_TESTS_ONLY)
        target_link_libraries(cataclysm PRIVATE cataclysm-common)
    endif ()

    if (CATA_SHADERS)
        add_dependencies(cataclysm-common cata_shaders)
    endif ()

    if (NOT CATA_TESTS_ONLY)
        if (COMMAND cata_copy_windows_lavapipe_runtime)
            cata_copy_windows_lavapipe_runtime(cataclysm)
        endif()
    endif ()
endif ()
