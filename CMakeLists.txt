cmake_minimum_required(VERSION 3.16)
project(proctor VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets)

add_executable(proctor
    resources/resources.qrc
    src/main.cpp
    src/MainWindow.h
    src/MainWindow.cpp
    src/shared/ProcessInfo.h
    src/shared/ProcessTarget.h
    src/shared/ProcessState.h
    src/shared/Theme.h
    src/shared/Theme.cpp
    src/shared/AuditLog.h
    src/shared/AuditLog.cpp
    src/processes/ProcessesTab.h
    src/processes/ProcessesTab.cpp
    src/processes/ProcReader.h
    src/processes/ProcReader.cpp
    src/processes/ProcessMonitor.h
    src/processes/ProcessMonitor.cpp
    src/processes/ProcessScanner.h
    src/processes/ProcessScanner.cpp
    src/processes/AppGrouper.h
    src/processes/AppGrouper.cpp
    src/processes/ProcessTree.h
    src/processes/ProcessTree.cpp
    src/processes/ProcessListView.h
    src/processes/ProcessListView.cpp
    src/processes/ProcessGraphView.h
    src/processes/ProcessGraphView.cpp
    src/processes/TargetPreviewDialog.h
    src/processes/TargetPreviewDialog.cpp
    src/control/ControlWindow.h
    src/control/ControlWindow.cpp
    src/control/SignalCatalog.h
    src/control/SignalCatalog.cpp
    src/performance/PerformanceTab.h
    src/performance/PerformanceTab.cpp
    src/performance/SystemStats.h
    src/performance/SystemStats.cpp
    src/performance/LineChart.h
    src/performance/LineChart.cpp
    src/performance/StatsBar.h
    src/performance/StatsBar.cpp
    src/activity/ActivityTab.h
    src/activity/ActivityTab.cpp
    src/control/ProcessActions.h
    src/control/ProcessActions.cpp
    src/control/SafetyPolicy.h
    src/control/SafetyPolicy.cpp
    src/control/ActionController.h
    src/control/ActionController.cpp
    src/alerts/AlertRule.h
    src/alerts/AlertManager.h
    src/alerts/AlertManager.cpp
    src/alerts/Notifier.h
    src/alerts/Notifier.cpp
)

set_target_properties(proctor PROPERTIES OUTPUT_NAME Proctor)
target_include_directories(proctor PRIVATE src)
target_link_libraries(proctor PRIVATE Qt6::Widgets)

# Desktop notifications over D-Bus (Linux). Optional so the build still works without it.
find_package(Qt6 QUIET COMPONENTS DBus)
if(Qt6DBus_FOUND)
    target_link_libraries(proctor PRIVATE Qt6::DBus)
    target_compile_definitions(proctor PRIVATE LPM_HAVE_DBUS)
endif()
