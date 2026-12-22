cmake_minimum_required(VERSION 3.16)
project(Nirea VERSION 0.14.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Wno-unused-parameter)
endif()

# The runtime is embedded in the compiler and written next to generated C.
set(RUNTIME_H ${CMAKE_CURRENT_SOURCE_DIR}/runtime/nirea_rt.h)
set(RUNTIME_C ${CMAKE_CURRENT_SOURCE_DIR}/runtime/nirea_rt.c)
set(EMBEDDED_RUNTIME ${CMAKE_CURRENT_BINARY_DIR}/embedded_runtime.c)
add_custom_command(
    OUTPUT ${EMBEDDED_RUNTIME}
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${EMBEDDED_RUNTIME}
            "-DINPUTS=nirea_rt_h=${RUNTIME_H}\;nirea_rt_c=${RUNTIME_C}"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS ${RUNTIME_H} ${RUNTIME_C} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    COMMENT "Embedding the Nirea runtime")

# Helpers used by both nirea and nireac.
set(SHARED_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/src/common.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/platform.c
    ${CMAKE_CURRENT_SOURCE_DIR}/src/toolchain.c)

add_executable(nirea
    src/main.c
    src/lexer.c
    src/parser.c
    src/types.c
    src/sema.c
    src/ownership.c
    src/codegen.c
    src/driver.c
    ${SHARED_SOURCES}
    ${EMBEDDED_RUNTIME})
target_include_directories(nirea PRIVATE src)
if(NOT WIN32)
    target_compile_definitions(nirea PRIVATE _POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
endif()

# nireac: C with small changes, a separate experiment. See nireac/README.md.
set(NIREAC_RUNTIME ${CMAKE_CURRENT_SOURCE_DIR}/nireac/runtime/nireac_rt)
set(EMBEDDED_NIREAC_RUNTIME ${CMAKE_CURRENT_BINARY_DIR}/embedded_nireac_runtime.c)
add_custom_command(
    OUTPUT ${EMBEDDED_NIREAC_RUNTIME}
    COMMAND ${CMAKE_COMMAND} -DOUTPUT=${EMBEDDED_NIREAC_RUNTIME}
            "-DINPUTS=nireac_rt_h=${NIREAC_RUNTIME}.h\;nireac_rt_c=${NIREAC_RUNTIME}.c"
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    DEPENDS ${NIREAC_RUNTIME}.h ${NIREAC_RUNTIME}.c ${CMAKE_CURRENT_SOURCE_DIR}/cmake/embed.cmake
    COMMENT "Embedding the Nireac runtime")

add_executable(nireac
    nireac/src/main.c
    nireac/src/emit.c
    nireac/src/lex.c
    nireac/src/resolve.c
    nireac/src/structs.c
    nireac/src/translate.c
    nireac/src/types.c
    ${EMBEDDED_NIREAC_RUNTIME}
    ${SHARED_SOURCES})
target_include_directories(nireac PRIVATE src nireac/src)
if(NOT WIN32)
    target_compile_definitions(nireac PRIVATE _POSIX_C_SOURCE=200809L _DEFAULT_SOURCE)
endif()

install(TARGETS nirea nireac RUNTIME DESTINATION bin)

include(CTest)
if(BUILD_TESTING)
    add_subdirectory(tests)
    add_subdirectory(nireac/tests nireac-tests) # build/nireac is the executable
endif()
