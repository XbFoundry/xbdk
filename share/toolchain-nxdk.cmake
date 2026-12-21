if(DEFINED ENV{NXDK_DIR})
    set(NXDK_DIR $ENV{NXDK_DIR})
else()
    message(FATAL_ERROR "The environment variable NXDK_DIR needs to be defined.")
endif()

set(CMAKE_SYSTEM_NAME Generic)
set(CMAKE_SYSTEM_VERSION 1)
set(CMAKE_SYSTEM_PROCESSOR i686)
set(TOOLCHAIN_PREFIX nxdk)
set(TOOL_OS_SUFFIX "")

if(CMAKE_HOST_WIN32)
    set(TOOL_OS_SUFFIX ".exe")
endif()

set(WIN32 1)

set(NXDK 1)

set(CMAKE_C_COMPILER "${NXDK_DIR}/bin/${TOOLCHAIN_PREFIX}-cc")
set(CMAKE_C_COMPILER_AR "llvm-ar")
set(CMAKE_C_COMPILER_RANLIB "llvm-ranlib")
string(CONCAT CMAKE_C_STANDARD_LIBRARIES
    "${NXDK_DIR}/lib/winapi.lib "
    "${NXDK_DIR}/lib/xboxkrnl.lib "
    "${NXDK_DIR}/lib/xboxrt.lib "
    "${NXDK_DIR}/lib/pdclib.lib "
    "${NXDK_DIR}/lib/nxdk_hal.lib "
    "${NXDK_DIR}/lib/nxdk.lib"
)
string(CONCAT CMAKE_C_LINK_EXECUTABLE
    "${NXDK_DIR}/bin/${TOOLCHAIN_PREFIX}-link <FLAGS> <CMAKE_C_LINK_FLAGS> <LINK_FLAGS> "
    "<OBJECTS> -out:<TARGET> <LINK_LIBRARIES>"
)
# Keep in sync with include paths in bin/nxdk-cc
set(CMAKE_C_STANDARD_INCLUDE_DIRECTORIES
        "${NXDK_DIR}/lib"
        "${NXDK_DIR}/lib/xboxrt/libc_extensions"
        "${NXDK_DIR}/lib/pdclib/include"
        "${NXDK_DIR}/lib/pdclib/platform/xbox/include"
        "${NXDK_DIR}/lib/winapi"
        "${NXDK_DIR}/lib/xboxrt/vcruntime"
)

set(CMAKE_CXX_COMPILER "${NXDK_DIR}/bin/${TOOLCHAIN_PREFIX}-cxx")
if(NOT DEFINED XBDK_CXX_EXCEPTIONS)
    option(XBDK_CXX_EXCEPTIONS "Enable C++ exception handling on Xbox" ON)
endif()
if(XBDK_CXX_EXCEPTIONS)
    set(_xbdk_libcxx "libc++-exceptions.lib")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fexceptions;-fcxx-exceptions>")
else()
    set(_xbdk_libcxx "libc++.lib")
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions;-fno-cxx-exceptions>")
endif()
set(CMAKE_CXX_STANDARD_LIBRARIES "${CMAKE_C_STANDARD_LIBRARIES} ${NXDK_DIR}/lib/${_xbdk_libcxx}")
string(CONCAT CMAKE_CXX_LINK_EXECUTABLE
    "${NXDK_DIR}/bin/${TOOLCHAIN_PREFIX}-link <FLAGS> <CMAKE_CXX_LINK_FLAGS> <LINK_FLAGS> "
    "<OBJECTS> -out:<TARGET> <LINK_LIBRARIES>"
)
# Keep in sync with include paths in bin/nxdk-cxx
set(CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES
        "${NXDK_DIR}/lib/libcxx/include"
        "${NXDK_DIR}/lib"
        "${NXDK_DIR}/lib/xboxrt/libc_extensions"
        "${NXDK_DIR}/lib/pdclib/include"
        "${NXDK_DIR}/lib/pdclib/platform/xbox/include"
        "${NXDK_DIR}/lib/winapi"
        "${NXDK_DIR}/lib/xboxrt/vcruntime"
)

set(CMAKE_ASM_NASM_OBJECT_FORMAT win32)

set(CMAKE_STATIC_LIBRARY_SUFFIX ".lib")
set(CMAKE_STATIC_LIBRARY_SUFFIX_C ".lib")
set(CMAKE_STATIC_LIBRARY_SUFFIX_CXX ".lib")

# Despite this, ABI detection fails due to https://gitlab.kitware.com/cmake/cmake/-/issues/20163
set(CMAKE_EXECUTABLE_SUFFIX ".exe")
set(CMAKE_EXECUTABLE_SUFFIX_C ".exe")
set(CMAKE_EXECUTABLE_SUFFIX_CXX ".exe")

set(CMAKE_SYSROOT "${NXDK_DIR}")
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# CMake expects these internal names when checking IPO support.
# cmake-lint: disable=C0103
set(_CMAKE_C_IPO_SUPPORTED_BY_CMAKE YES)
# cmake-lint: disable=C0103
set(_CMAKE_C_IPO_MAY_BE_SUPPORTED_BY_COMPILER YES)
set(CMAKE_C_COMPILE_OPTIONS_IPO -flto)

set(PKG_CONFIG_EXECUTABLE "${NXDK_DIR}/bin/nxdk-pkg-config" CACHE STRING "Path to pkg-config")

# Fix generation of ninja depfiles
set(CMAKE_DEPFILE_FLAGS_C "-MD -MF <OBJECT>.d")
set(CMAKE_DEPFILE_FLAGS_CXX "-MD -MF <OBJECT>.d")
set(CMAKE_C_DEPFILE_FORMAT gcc)

set(CMAKE_USER_MAKE_RULES_OVERRIDE "${NXDK_DIR}/share/nxdk-rules-override.cmake")
