set(VCPKG_TARGET_ARCHITECTURE x64)
set(VCPKG_CRT_LINKAGE static)
set(VCPKG_LIBRARY_LINKAGE static)

set(VCPKG_ENV_PASSTHROUGH_UNTRACKED "LLVMInstallDir;LLVMToolsVersion") 

set(VCPKG_CHAINLOAD_TOOLCHAIN_FILE "${CMAKE_CURRENT_LIST_DIR}/win-clang.toolchain.cmake")
set(VCPKG_LOAD_VCVARS_ENV ON)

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
