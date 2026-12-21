get_filename_component(_xbdk_config_prefix "${CMAKE_CURRENT_LIST_DIR}/../../.." REALPATH)
if(NOT _xbdk_config_prefix STREQUAL _xbdk_prefix OR NOT EXISTS "${NXDK_DIR}/.xbdk-runtime")
    set(XBDK_FOUND FALSE)
    set(XBDK_NOT_FOUND_MESSAGE "Select this installation's share/xbdk/cmake/toolchain.cmake before project().")
    return()
endif()

if(NOT TARGET XBDK::Runtime)
    add_library(XBDK::Runtime INTERFACE IMPORTED GLOBAL)
    # The toolchain already links the standard archives. Track their timestamps
    # in consumers without passing the same archives to the linker twice.
    separate_arguments(_xbdk_standard_archives UNIX_COMMAND "${CMAKE_CXX_STANDARD_LIBRARIES}")
    set_property(TARGET XBDK::Runtime PROPERTY INTERFACE_LINK_DEPENDS "${_xbdk_standard_archives}")

    add_library(XBDK::Pbkit STATIC IMPORTED GLOBAL)
    set_target_properties(XBDK::Pbkit PROPERTIES
        IMPORTED_LOCATION "${NXDK_DIR}/lib/pbkit.lib"
        INTERFACE_LINK_LIBRARIES XBDK::Runtime)

    add_library(XBDK::WinMM STATIC IMPORTED GLOBAL)
    set_target_properties(XBDK::WinMM PROPERTIES
        IMPORTED_LOCATION "${NXDK_DIR}/lib/winmm.lib"
        INTERFACE_INCLUDE_DIRECTORIES "${NXDK_DIR}/lib/winapi/winmm"
        INTERFACE_LINK_LIBRARIES XBDK::Runtime)

    add_library(XBDK::AutomountD STATIC IMPORTED GLOBAL)
    set_target_properties(XBDK::AutomountD PROPERTIES
        IMPORTED_LOCATION "${NXDK_DIR}/lib/nxdk_automount_d.lib"
        INTERFACE_LINK_LIBRARIES XBDK::Runtime
        INTERFACE_LINK_OPTIONS "-include:_automount_d_drive")
endif()

# Import one or more Xbox pkg-config modules as a CMake target.
function(xbdk_import_pkgconfig target)
    if(NOT ARGN)
        message(FATAL_ERROR "xbdk_import_pkgconfig requires at least one pkg-config module.")
    endif()
    if(TARGET "${target}")
        return()
    endif()
    find_package(PkgConfig REQUIRED)

    string(SHA256 identity "${target};${ARGN}")
    set(prefix "_XBDK_PC_${identity}")
    pkg_check_modules(${prefix} REQUIRED IMPORTED_TARGET GLOBAL ${ARGN})
    set(import_target "PkgConfig::${prefix}")
    get_target_property(options "${import_target}" INTERFACE_LINK_OPTIONS)
    if(options)
        # Xbox .pc files name .lib archives directly. Record the archives as
        # libraries so Make and Ninja relink users when an archive changes.
        set(archives ${options})
        list(FILTER archives INCLUDE REGEX "^([A-Za-z]:)?/.*\\.lib$")
        if(archives)
            list(FILTER options EXCLUDE REGEX "^([A-Za-z]:)?/.*\\.lib$")
            set_property(TARGET "${import_target}" PROPERTY INTERFACE_LINK_OPTIONS "${options}")
            set_property(TARGET "${import_target}" APPEND PROPERTY INTERFACE_LINK_LIBRARIES ${archives})
        endif()
    endif()
    add_library("${target}" ALIAS "${import_target}")
endfunction()

include("${CMAKE_CURRENT_LIST_DIR}/packaging.cmake")
