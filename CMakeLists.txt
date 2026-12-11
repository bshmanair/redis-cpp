cmake_minimum_required(VERSION 4.5.1 FATAL_ERROR)

# Standard modules and standard library

option(ENABLE_STD_MODULES "Enable C++ standard library modules (import std;)" ON)
option(USE_LIBCXX "Use libc++ instead of libstdc++ for Clang" ON)

if(USE_LIBCXX)
    set(_IS_CLANG FALSE)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(_IS_CLANG TRUE)
    elseif(NOT DEFINED CMAKE_CXX_COMPILER_ID AND CMAKE_CXX_COMPILER MATCHES "clang")
        set(_IS_CLANG TRUE)
    endif()

    if(_IS_CLANG)
        set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -stdlib=libc++")
        set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -stdlib=libc++")
        set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -stdlib=libc++")
    endif()
    unset(_IS_CLANG)
endif()

project(redis-cpp LANGUAGES CXX)

# Toolchain and standard configuration

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT MSVC)
    set(CMAKE_LINKER_TYPE MOLD)
endif()

if(NOT ENABLE_STD_MODULES)
    set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
elseif(MSVC)
    add_compile_options(/permissive- /utf-8)
endif()

# ccache

option(ENABLE_CCACHE "Enable compiler caching using ccache" ON)
if(ENABLE_CCACHE)
    find_program(CCACHE_PROGRAM ccache)
    if(CCACHE_PROGRAM)
        if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" AND ENABLE_STD_MODULES)
            message(WARNING "ccache disabled for GCC: incompatible with GCC C++ module dependency scanning")
        else()
            set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
            message(STATUS "ccache is enabled and will cache compiler output")
        endif()
    else()
        message(WARNING "ccache option is ON but ccache program was not found")
    endif()
endif()

# sanitizers

set(SANITIZER "address" CACHE STRING "Sanitizer to enable: address, thread, memory, or none")
set_property(CACHE SANITIZER PROPERTY STRINGS "address" "thread" "memory" "none")

if(NOT SANITIZER STREQUAL "none")
    if(SANITIZER STREQUAL "address")
        if(MSVC)
            add_compile_options(/fsanitize=address)
            message(STATUS "Sanitizers enabled: Address (MSVC)")
        else()
            add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
            add_link_options(-fsanitize=address,undefined)
            message(STATUS "Sanitizers enabled: Address, Undefined Behavior")
        endif()
    elseif(SANITIZER STREQUAL "thread")
        if(MSVC)
            message(FATAL_ERROR "ThreadSanitizer (TSan) is not supported on MSVC.")
        endif()
        add_compile_options(-fsanitize=thread,undefined -fno-omit-frame-pointer)
        add_link_options(-fsanitize=thread,undefined)
        message(STATUS "Sanitizers enabled: Thread, Undefined Behavior")
    elseif(SANITIZER STREQUAL "memory")
        if(MSVC OR CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
            message(FATAL_ERROR "MemorySanitizer (MSan) is only supported on Clang.")
        endif()
        add_compile_options(-fsanitize=memory,undefined -fsanitize-memory-track-origins -fno-omit-frame-pointer)
        add_link_options(-fsanitize=memory,undefined)
        message(STATUS "Sanitizers enabled: Memory, Undefined Behavior")
    endif()
endif()

# warnings configuration

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/warnings.cmake")
    include(warnings.cmake)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
        set(PROJECT_FLAGS ${COMMON_WARNING_FLAGS} ${CLANG_ONLY_WARNING_FLAGS})
    elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        set(PROJECT_FLAGS ${COMMON_WARNING_FLAGS} ${GCC_ONLY_WARNING_FLAGS})
    elseif(MSVC)
        set(PROJECT_FLAGS /W4 /permissive- /EHsc)
    endif()
elseif(MSVC)
    set(PROJECT_FLAGS /W4 /permissive- /EHsc)
endif()

# target definition

file(GLOB_RECURSE CPP_SOURCES CONFIGURE_DEPENDS "src/*.cpp" "src/*.hpp")
file(GLOB_RECURSE CPPM_SOURCES CONFIGURE_DEPENDS "src/*.cppm")
set_source_files_properties(${CPPM_SOURCES} SKIP_PRECOMPILE_HEADERS TRUE)

add_executable(app ${CPP_SOURCES})
target_sources(app PRIVATE FILE_SET CXX_MODULES BASE_DIRS src FILES ${CPPM_SOURCES})

add_executable(test "scratchpad/main.cpp")
target_sources(test PRIVATE FILE_SET CXX_MODULES BASE_DIRS src FILES ${CPPM_SOURCES})

# precompiled headers

#target_precompile_headers(app PRIVATE
#    <sys/types.h>
#    <arpa/inet.h>
#    <netdb.h>
#    <sys/socket.h>
#    <unistd.h>
#)

# standard library module linking

if(ENABLE_STD_MODULES)
    if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU" OR (CMAKE_CXX_COMPILER_ID STREQUAL "Clang" AND NOT USE_LIBCXX))
        target_link_libraries(app PRIVATE stdc++exp)
    endif()
endif()

# IPO / LTO support

include(CheckIPOSupported)
check_ipo_supported(RESULT ipo_supported OUTPUT error)
if(ipo_supported)
    message(STATUS "IPO/LTO is supported and enabled (Release only).")
    set_target_properties(app PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
else()
    message(WARNING "IPO/LTO not supported: ${error}")
endif()

# Optimization options

option(ENABLE_NO_PLT "Bypass Procedure Linkage Table (PLT) stubs" OFF)
option(ENABLE_NO_MATH_ERRNO "Disable math errno checks for faster vectorization" OFF)
option(ENABLE_FAST_MATH "Enable aggressive floating-point optimizations (fast math)" OFF)
option(ENABLE_AVX512 "Prefer 512-bit vector width for AVX-512 auto-vectorization" OFF)
option(ENABLE_GCC_EXTRA_OPTS "Enable extra GCC optimizations" OFF)
option(ENABLE_SPLIT_DWARF "Use split DWARF for faster debug link times" OFF)
option(ENABLE_WARNINGS_IN_RELEASE "Enable the warning flags suite in Release mode" OFF)

if(MSVC)
    target_compile_options(app PRIVATE $<$<CONFIG:Release>:/O2>)
else()
    target_compile_options(app PRIVATE $<$<CONFIG:Release>:-O3 -march=native>)
endif()

if(ENABLE_WARNINGS_IN_RELEASE)
    target_compile_options(app PRIVATE ${PROJECT_FLAGS})
else()
    target_compile_options(app PRIVATE $<$<NOT:$<CONFIG:Release>>:${PROJECT_FLAGS}>)
endif()

if(ENABLE_NO_PLT AND NOT MSVC)
    target_compile_options(app PRIVATE $<$<CONFIG:Release>:-fno-plt>)
endif()

if(ENABLE_NO_MATH_ERRNO AND NOT MSVC)
    target_compile_options(app PRIVATE $<$<CONFIG:Release>:-fno-math-errno>)
endif()

if(ENABLE_FAST_MATH)
    if(MSVC)
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:/fp:fast>)
    else()
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:-ffast-math>)
    endif()
endif()

if(ENABLE_AVX512)
    if(MSVC)
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:/arch:AVX512>)
    else()
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:-mprefer-vector-width=512>)
    endif()
endif()

if(ENABLE_GCC_EXTRA_OPTS AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(app PRIVATE
        $<$<CONFIG:Release>:-funroll-loops -floop-nest-optimize -fno-signed-zeros -fno-trapping-math>
    )
endif()

if(ENABLE_SPLIT_DWARF AND NOT MSVC)
    target_compile_options(app PRIVATE $<$<NOT:$<CONFIG:Release>>:-gsplit-dwarf>)
    target_link_options(app PRIVATE $<$<NOT:$<CONFIG:Release>>:-gsplit-dwarf>)
endif()

# Profile-guided optimization

option(ENABLE_PGO_GENERATE "Build with PGO instrumentation" OFF)
option(ENABLE_PGO_USE "Build utilizing PGO profile data" OFF)

if(ENABLE_PGO_GENERATE)
    if(MSVC)
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:/GL>)
        target_link_options(app PRIVATE $<$<CONFIG:Release>:/LTCG:PGINSTRUMENT>)
    else()
        target_compile_options(app PRIVATE -fprofile-generate)
        target_link_options(app PRIVATE -fprofile-generate)
    endif()
elseif(ENABLE_PGO_USE)
    if(MSVC)
        target_compile_options(app PRIVATE $<$<CONFIG:Release>:/GL>)
        target_link_options(app PRIVATE $<$<CONFIG:Release>:/LTCG:PGOPTIMIZE>)
    else()
        target_compile_options(app PRIVATE -fprofile-use)
        target_link_options(app PRIVATE -fprofile-use)
    endif()
endif()

# Memory allocator
set(ALLOCATOR "system" CACHE STRING "Memory allocator to use: system, mimalloc, or jemalloc")
set_property(CACHE ALLOCATOR PROPERTY STRINGS "system" "mimalloc" "jemalloc")

if(ALLOCATOR STREQUAL "mimalloc")
    find_package(mimalloc REQUIRED)
    target_link_libraries(app PRIVATE mimalloc)
elseif(ALLOCATOR STREQUAL "jemalloc")
    find_library(JEMALLOC_LIBRARY NAMES jemalloc REQUIRED)
    find_path(JEMALLOC_INCLUDE_DIR NAMES jemalloc/jemalloc.h)
    target_link_libraries(app PRIVATE ${JEMALLOC_LIBRARY})
    if(JEMALLOC_INCLUDE_DIR)
        target_include_directories(app PRIVATE ${JEMALLOC_INCLUDE_DIR})
    endif()
endif()