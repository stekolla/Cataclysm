file(GLOB CATACLYSM_TEST_SOURCES CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/character/*.cpp)

# Catch2 v2 uses __COUNTER__, which Clang 22 reports under -Wpedantic.
set(CATCH2_COMPILE_OPTIONS $<$<CXX_COMPILER_ID:Clang>:-Wno-c2y-extensions>)

if (CATA_TESTS_ONLY)
    if (EMSCRIPTEN OR TILES OR SOUND OR CATA_SDL)
        message(FATAL_ERROR "Native tests require the Linux headless test-only configuration.")
    endif()

    add_executable(cata_test ${CATACLYSM_TEST_SOURCES})
    target_link_libraries(cata_test PRIVATE cataclysm-common)
    target_compile_options(cata_test PRIVATE ${CATCH2_COMPILE_OPTIONS})
    target_compile_definitions(cata_test PRIVATE CATCH_CONFIG_ENABLE_BENCHMARKING)
    add_executable(cata_inspect EXCLUDE_FROM_ALL tools/game_inspect.cpp fake_messages.cpp)
    target_link_libraries(cata_inspect PRIVATE cataclysm-common)
    add_executable(cata_playtest EXCLUDE_FROM_ALL tools/game_playtest.cpp ${CMAKE_SOURCE_DIR}/src/messages.cpp)
    target_link_libraries(cata_playtest PRIVATE cataclysm-common)
    add_test(
        NAME unit
        COMMAND $<TARGET_FILE:cata_test> --rng-seed 1 --unit-tests
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_test(
        NAME data
        COMMAND $<TARGET_FILE:cata_test> --rng-seed 1 --data-tests
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
    add_test(
        NAME integration
        COMMAND $<TARGET_FILE:cata_test> --rng-seed 1 --integration-tests
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
elseif (EMSCRIPTEN AND TILES)
    add_executable(cata_test-tiles ${CATACLYSM_TEST_SOURCES})
    target_link_libraries(cata_test-tiles PRIVATE cataclysm-tiles-common)
    target_compile_options(cata_test-tiles PRIVATE ${CATCH2_COMPILE_OPTIONS})
    target_compile_definitions(cata_test-tiles PRIVATE CATCH_CONFIG_ENABLE_BENCHMARKING)
    set_property(TARGET cata_test-tiles PROPERTY CATA_WASM_TEST_RUNNER ON)
    cata_configure_web_target(cata_test-tiles)

    add_test(
        NAME test-tiles
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_SOURCE_DIR}/scripts/run-wasm-tests.py
            $<TARGET_FILE:cata_test-tiles> --test-only
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR})
else()
    message(FATAL_ERROR "Tests are supported only in the Linux native test-only and Emscripten tiles configurations.")
endif()
