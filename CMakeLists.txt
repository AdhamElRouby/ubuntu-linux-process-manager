cmake_minimum_required(VERSION 3.16)
project(lpm VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(lpm
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/shared/ProcessInfo.h
    src/shared/ProcessTarget.h
    src/shared/AuditLog.h
    src/shared/AuditLog.cpp
    src/processes/ProcessesTab.h
    src/processes/ProcessesTab.cpp
    src/control/ControlWindow.h
    src/control/ControlWindow.cpp
    src/control/SignalCatalog.h
    src/performance/PerformanceTab.h
    src/performance/PerformanceTab.cpp
    src/activity/ActivityTab.h
    src/activity/ActivityTab.cpp
)

target_include_directories(lpm PRIVATE src)
target_link_libraries(lpm PRIVATE Qt6::Widgets)
