# Parent project does not export its library target, so this CML implicitly
# depends on being added from it, i.e. the testing is done only from the build
# tree and is not feasible from an install location

project(ctBrowse_tests LANGUAGES CXX)

# ---- Dependencies ----

find_package(Catch2 REQUIRED)
include(Catch)

# ---- Tests ----

create_exe_target(ctb_test)

target_sources(ctb_test
   PRIVATE
      "ctb_test.cpp"
      "async_cancellation_tests.cpp"
      "io_manager_tests.cpp"
      "asio_bridge_tests.cpp"
      "table_record_tests.cpp"
      "date_parse_tests.cpp"
      "dataset_tests.cpp"
      "alloc_counter.cpp"
      "alloc_counter.h"
)

# tests may exercise ctBrowse_lib's internal (non-public) headers, e.g. "async/IoManager.h"
target_include_directories(ctb_test
   PRIVATE
      "${CMAKE_SOURCE_DIR}/ctBrowse_lib"
)

target_link_libraries(ctb_test
   PRIVATE
      ctBrowse_lib
      Catch2::Catch2WithMain
)

catch_discover_tests(ctb_test)
add_folders(Test)
