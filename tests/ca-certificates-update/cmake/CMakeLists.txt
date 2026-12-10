find_package(XBDK CONFIG REQUIRED)
xbdk_import_pkgconfig(XbdkTest::CaCertificatesUpdate ca-certificates-update)

add_executable(ca-certificates-update-link main.cpp)
target_link_libraries(ca-certificates-update-link PRIVATE XbdkTest::CaCertificatesUpdate)
