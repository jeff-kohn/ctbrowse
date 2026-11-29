set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)
set(VCPKG_CXX_FLAGS -DWIN32 -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000000)
set(VCPKG_C_FLAGS -DWIN32 -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -DNTDDI_VERSION=0x0A000000)

set(SPDLOG_FMT_EXTERNAL ON)

# wxWidgets "UTF-8 everywhere" build configuration (replaces the former wxwidgets overlay port).
# vcpkg_cmake_configure appends VCPKG_CMAKE_CONFIGURE_OPTIONS after the port's own options, so these
# are passed to (and override) the wxWidgets library build itself, and end up in its generated setup.h.
if(PORT STREQUAL "wxwidgets")
    set(WXWIDGETS_USE_STD_CONTAINERS ON)
    set(WXWIDGETS_USE_STL OFF)
    set(VCPKG_CMAKE_CONFIGURE_OPTIONS
        -DwxUSE_UNICODE_UTF8=ON
        -DwxUSE_UTF8_LOCALE_ONLY=ON
        -DwxUSE_UNSAFE_WXSTRING_CONV=OFF
        -DwxUSE_OPENGL=OFF  # wxUSE_GLCANVAS=OFF alone is overridden by wx's init.cmake
    )
endif()
