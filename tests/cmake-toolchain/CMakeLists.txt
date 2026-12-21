cmake_minimum_required(VERSION 3.24)

project(xbdk_cmake_toolchain LANGUAGES C CXX)

if(NOT CMAKE_STATIC_LIBRARY_PREFIX STREQUAL "")
    message(FATAL_ERROR "Xbox static libraries should use the name.lib convention.")
endif()
find_library(XBOX_KERNEL_ARCHIVE NAMES xboxkrnl PATHS "${NXDK_DIR}/lib"
    NO_DEFAULT_PATH NO_CMAKE_FIND_ROOT_PATH NO_CACHE REQUIRED)

option(XBDK_TEST_INSTALLED_SDK "Exercise the installed XBDK CMake package" OFF)

add_executable(hello-c ../../samples/hello/main.c)
add_executable(hello-cxx ../../samples/hello++/main.cpp)

if(XBDK_TEST_INSTALLED_SDK)
    add_subdirectory(discover)
    target_link_libraries(hello-c PRIVATE XBDK::Runtime)
    target_link_libraries(hello-cxx PRIVATE XBDK::Pbkit XBDK::WinMM XBDK::AutomountD)
    add_executable(winmm-link winmm.c)
    target_link_libraries(winmm-link PRIVATE XBDK::WinMM)
endif()

include(CheckCSourceCompiles)
check_c_source_compiles([=[
    #include <stdio.h>
    #if !defined(NXDK) || XBOX != 1
    #error Missing Xbox target defines
    #endif
    int main(void) { return puts("xbdk"); }
]=] XBDK_CMAKE_CAN_LINK)
if(NOT XBDK_CMAKE_CAN_LINK)
    message(FATAL_ERROR "The Xbox runtime is unavailable during try_compile.")
endif()

# Projects that select policies through 3.23 use legacy whole-project propagation.
cmake_policy(PUSH)
cmake_policy(VERSION 3.23)
try_compile(XBDK_CMAKE_CAN_BUILD_PROJECT
    "${CMAKE_CURRENT_BINARY_DIR}/try-project" "${CMAKE_CURRENT_SOURCE_DIR}/try-project" xbdk_try_project
    CMAKE_FLAGS "-DXBDK_EXPECTED_BUILD_ROOT:PATH=${XBDK_BUILD_ROOT}"
    OUTPUT_VARIABLE _project_output)
cmake_policy(POP)
if(NOT XBDK_CMAKE_CAN_BUILD_PROJECT)
    message(FATAL_ERROR "The Xbox runtime is unavailable to a whole-project try_compile:\n${_project_output}")
endif()

option(XBDK_TEST_ZLIB "Exercise discovery of the installed Xbox zlib package" OFF)
if(XBDK_TEST_INSTALLED_SDK AND XBDK_TEST_ZLIB)
    find_path(XBOX_ZLIB_INCLUDE_DIR NAMES zlib.h REQUIRED)
    find_library(XBOX_ZLIB_ARCHIVE NAMES zlib REQUIRED)
    if(NOT XBOX_ZLIB_ARCHIVE STREQUAL "${_xbdk_prefix}/lib/libzlib.lib")
        message(FATAL_ERROR "find_library did not resolve the installed Xbox zlib archive: ${XBOX_ZLIB_ARCHIVE}")
    endif()

    xbdk_import_pkgconfig(XbdkTest::Zlib zlib)
    get_target_property(_libraries XbdkTest::Zlib INTERFACE_LINK_LIBRARIES)
    if(NOT "${XBOX_ZLIB_ARCHIVE}" IN_LIST _libraries)
        message(FATAL_ERROR "The Xbox zlib archive is missing from the link interface.")
    endif()
    add_executable(zlib-link zlib.c)
    target_link_libraries(zlib-link PRIVATE XBDK::Runtime XbdkTest::Zlib)
endif()

if(XBDK_TEST_INSTALLED_SDK)
    set(_disc "${CMAKE_CURRENT_BINARY_DIR}/hello-disc")
    set(_payload "${CMAKE_CURRENT_BINARY_DIR}/payload.txt")
    file(GENERATE OUTPUT "${_payload}" CONTENT "XBDK CMake package test\n")
    # Simulate a staging target that replaces the contents of its disc directory.
    add_custom_target(stage-disc
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${_disc}"
        COMMAND "${CMAKE_COMMAND}" -E rm -f "${_disc}/default.xbe" "${_disc}/payload.txt"
        COMMAND "${CMAKE_COMMAND}" -E copy "${_payload}" "${_disc}/payload.txt"
        BYPRODUCTS "${_disc}/payload.txt"
        COMMENT "Stage the Xbox sample disc"
        VERBATIM)
    add_subdirectory(xbe)
    xbdk_add_iso(hello_iso ALL TARGET hello-cxx TITLE "XBDK C++ sample" TITLE_ID 0xFFFF0002
        OUTPUT images/hello.iso STAGING_DIR "${_disc}" DEPENDS stage-disc "${_disc}/payload.txt")

    enable_testing()
    add_test(NAME check-packaged-images
        COMMAND "${CMAKE_COMMAND}" -E env "PATH=${_xbdk_host_path}" "${CMAKE_COMMAND}"
            "-DXBE=${CMAKE_CURRENT_BINARY_DIR}/hello.xbe"
            "-DISO=${CMAKE_CURRENT_BINARY_DIR}/images/hello.iso"
            "-DEXTRACT_XISO=${_XBDK_EXTRACT_XISO}"
            "-DCXBE=${_XBDK_CXBE}"
            "-DPE=$<TARGET_FILE:hello-c>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/verify-images.cmake")
endif()
