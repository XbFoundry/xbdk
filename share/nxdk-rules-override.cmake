# Default to name.lib. Existing Pacman recipes can retain their published libname.lib filenames.
set(CMAKE_STATIC_LIBRARY_PREFIX "${XBDK_STATIC_LIBRARY_PREFIX}")
set(CMAKE_FIND_LIBRARY_PREFIXES "" "lib")
set(CMAKE_FIND_LIBRARY_SUFFIXES ".lib")
