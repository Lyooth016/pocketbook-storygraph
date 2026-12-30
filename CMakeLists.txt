cmake_minimum_required(VERSION 3.16)
project(pocketbook_storygraph VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(POCKETBOOK_BUILD_CLI "Build the host command-line tool" ON)
option(POCKETBOOK_BUILD_APP "Build the native InkView application" OFF)
set(PB_SDK_INCLUDE "${CMAKE_SOURCE_DIR}/sdk/include" CACHE PATH "InkView SDK header directory")

add_library(sqlite3_vendor STATIC vendor/sqlite/sqlite3.c)
target_include_directories(sqlite3_vendor PUBLIC "${CMAKE_SOURCE_DIR}/vendor/sqlite")
target_compile_definitions(sqlite3_vendor PRIVATE
    SQLITE_THREADSAFE=0
    SQLITE_DEFAULT_MEMSTATUS=0
    SQLITE_DQS=0
    SQLITE_OMIT_DEPRECATED
    SQLITE_OMIT_LOAD_EXTENSION
    SQLITE_OMIT_SHARED_CACHE
    SQLITE_OMIT_PROGRESS_CALLBACK
)
add_library(storygraph_core
    src/csv.c
    src/model.c
    src/pocketbook.c
    src/storage.c
    src/storygraph.c
    src/view.c
)
target_include_directories(storygraph_core PUBLIC "${CMAKE_SOURCE_DIR}/src")
target_compile_options(storygraph_core PRIVATE -Wall -Wextra -Wpedantic)
target_link_libraries(storygraph_core PUBLIC sqlite3_vendor)

if(POCKETBOOK_BUILD_CLI)
    add_executable(pocketbook-storygraph-cli src/cli_main.c)
    target_link_libraries(pocketbook-storygraph-cli PRIVATE storygraph_core)
    target_compile_options(pocketbook-storygraph-cli PRIVATE -Wall -Wextra -Wpedantic)
endif()

if(POCKETBOOK_BUILD_APP)
    if(NOT EXISTS "${PB_SDK_INCLUDE}/inkview.h")
        message(FATAL_ERROR "inkview.h not found in ${PB_SDK_INCLUDE}; run ./pb setup")
    endif()
    add_executable(pocketbook-storygraph.app src/app_main.c src/ui.c)
    target_include_directories(pocketbook-storygraph.app PRIVATE "${PB_SDK_INCLUDE}")
    target_link_libraries(pocketbook-storygraph.app PRIVATE storygraph_core inkview)
    target_compile_options(pocketbook-storygraph.app PRIVATE -Wall -Wextra -Wpedantic)
    if(CMAKE_BUILD_TYPE STREQUAL "Release")
        target_link_options(pocketbook-storygraph.app PRIVATE -s)
    endif()
endif()

include(CTest)
if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    add_executable(storygraph-core-tests tests/test_core.c)
    target_link_libraries(storygraph-core-tests PRIVATE storygraph_core)
    target_compile_options(storygraph-core-tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(
        NAME storygraph-core-tests
        COMMAND storygraph-core-tests
            "${CMAKE_SOURCE_DIR}/tests/fixtures/storygraph-export.csv"
            "${CMAKE_CURRENT_BINARY_DIR}/test-library.csv"
    )
    add_executable(storygraph-view-tests tests/test_view.c)
    target_link_libraries(storygraph-view-tests PRIVATE storygraph_core)
    target_compile_options(storygraph-view-tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(NAME storygraph-view-tests COMMAND storygraph-view-tests)
    add_executable(storygraph-pocketbook-tests tests/test_pocketbook.c)
    target_link_libraries(storygraph-pocketbook-tests PRIVATE storygraph_core)
    target_compile_options(storygraph-pocketbook-tests PRIVATE -Wall -Wextra -Wpedantic)
    add_test(
        NAME storygraph-pocketbook-tests
        COMMAND storygraph-pocketbook-tests "${CMAKE_CURRENT_BINARY_DIR}/pocketbook-fixture.db"
    )
    add_executable(storygraph-ui-tests tests/test_ui_events.c)
    target_include_directories(storygraph-ui-tests PRIVATE
        "${CMAKE_SOURCE_DIR}/tests/fake_inkview"
        "${CMAKE_SOURCE_DIR}/src"
    )
    target_link_libraries(storygraph-ui-tests PRIVATE storygraph_core)
    target_compile_options(storygraph-ui-tests PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME storygraph-ui-tests COMMAND storygraph-ui-tests)
endif()
