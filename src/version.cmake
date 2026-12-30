if (GIT_EXECUTABLE)
    execute_process(
        COMMAND ${GIT_EXECUTABLE} describe --tags --always --dirty --match "[0-9A-Z]*.[0-9A-Z]*"
        OUTPUT_VARIABLE VERSION
        OUTPUT_STRIP_TRAILING_WHITESPACE
        RESULT_VARIABLE version_result
        ERROR_QUIET)
endif ()
if (NOT GIT_EXECUTABLE OR NOT version_result EQUAL 0)
    if ("$ENV{CATA_SOURCE_REVISION}" MATCHES "^[0-9a-f]+$")
        set(VERSION "$ENV{CATA_SOURCE_REVISION}")
    else ()
        set(VERSION "unversioned")
    endif ()
endif ()

configure_file(${SRC} ${DST} @ONLY)
