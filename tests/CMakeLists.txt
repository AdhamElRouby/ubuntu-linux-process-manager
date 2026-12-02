# Proctor test suite: unit/integration tests, benchmark, GUI walkthrough and stress helpers.
# Standalone so the main build and CI are unchanged:
#   cmake -S tests -B build-tests && cmake --build build-tests -j && (cd build-tests && ctest --output-on-failure)
cmake_minimum_required(VERSION 3.16)
project(proctor_tests LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Test)
find_package(Qt6 QUIET COMPONENTS DBus)

# Every app source except main.cpp, compiled once and linked into each test.
set(APP_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
file(GLOB_RECURSE APP_SOURCES ${APP_DIR}/src/*.cpp ${APP_DIR}/src/*.h)
list(FILTER APP_SOURCES EXCLUDE REGEX ".*/src/main\\.cpp$")
add_library(proctor_core OBJECT ${APP_SOURCES} ${APP_DIR}/resources/resources.qrc)
target_include_directories(proctor_core PUBLIC ${APP_DIR}/src ${CMAKE_CURRENT_SOURCE_DIR}/unit)
target_link_libraries(proctor_core PUBLIC Qt6::Widgets)
if(Qt6DBus_FOUND)
    target_link_libraries(proctor_core PUBLIC Qt6::DBus)
    target_compile_definitions(proctor_core PUBLIC LPM_HAVE_DBUS)
endif()

enable_testing()
function(proctor_test name)
    add_executable(${name} unit/${name}.cpp unit/helpers.h)
    target_link_libraries(${name} PRIVATE proctor_core Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 180)
endfunction()

proctor_test(test_procreader)
proctor_test(test_grouping)
proctor_test(test_safety)
proctor_test(test_actions)
proctor_test(test_alerts)
proctor_test(test_auditlog)
proctor_test(test_systemstats)
proctor_test(test_monitor)

# Benchmark: refresh pipeline latency (scan, grouping, tree, UI update).
add_executable(proctor_bench bench/proctor_bench.cpp)
target_link_libraries(proctor_bench PRIVATE proctor_core)

# GUI walkthrough: drives the real windows and dialogs and saves screenshots.
add_executable(proctor_gui_walkthrough gui/gui_walkthrough.cpp)
target_link_libraries(proctor_gui_walkthrough PRIVATE proctor_core Qt6::Test)

# Small C helpers for stress / edge-case scenarios.
add_executable(fork_chain stress/fork_chain.c)
add_executable(make_zombies stress/make_zombies.c)
add_executable(spawn_many stress/spawn_many.c)
