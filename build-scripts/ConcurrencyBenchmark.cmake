# Experimental kernels stay out of the player and its data package.
function(cata_concurrency_module target)
    add_executable(${target} EXCLUDE_FROM_ALL
        "${CMAKE_SOURCE_DIR}/src/platform/concurrency_benchmark.cpp"
        "${CMAKE_SOURCE_DIR}/src/platform/concurrency_workloads.cpp"
        "${CMAKE_SOURCE_DIR}/src/overmap/overmap_noise.cpp"
        "${CMAKE_SOURCE_DIR}/src/math/simplexnoise.cpp")
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/src")
    target_compile_options(${target} PRIVATE -O2)
    target_link_options(${target} PRIVATE -O2 --no-entry -fwasm-exceptions
        -sENVIRONMENT=web,worker -sMODULARIZE=1 -sEXPORT_ES6=1 -sFILESYSTEM=0
        -sUSE_ZLIB=1 -sALLOW_MEMORY_GROWTH=1 -sEXPORTED_RUNTIME_METHODS=HEAPU32)
    set_target_properties(${target} PROPERTIES SUFFIX ".mjs"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/concurrency")
endfunction()

cata_concurrency_module(concurrency-serial)
cata_concurrency_module(concurrency-pool)
target_sources(concurrency-pool PRIVATE "${CMAKE_SOURCE_DIR}/src/thread_pool.cpp")
target_compile_definitions(concurrency-pool PRIVATE CATA_POOL_BENCHMARK)
target_compile_options(concurrency-pool PRIVATE -pthread)
target_link_options(concurrency-pool PRIVATE -pthread
    "-sPTHREAD_POOL_SIZE=Module['workerCount']" -sPTHREAD_POOL_SIZE_STRICT=2)
add_custom_target(concurrency-benchmark DEPENDS concurrency-serial concurrency-pool)
