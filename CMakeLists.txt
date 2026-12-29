cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()

project(ClipboardSecurityGuard
    VERSION 0.4.0
    DESCRIPTION "Local-only Windows clipboard security utility"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

option(CSG_BUILD_PHASE0_SPIKE "Build Phase 0 feasibility spike executable" ON)
option(CSG_BUILD_TESTS "Build automated tests" ON)

if(NOT WIN32)
    message(FATAL_ERROR "ClipboardSecurityGuard targets Windows x64 only.")
endif()

add_library(csg_compiler_flags INTERFACE)
if(MSVC)
    target_compile_options(csg_compiler_flags INTERFACE
        /W4
        /permissive-
        /utf-8
        /EHsc
        /Zc:__cplusplus
    )
    target_compile_definitions(csg_compiler_flags INTERFACE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        _WIN32_WINNT=0x0A00
    )
endif()

# Core Win32 platform library (no Qt dependency)
add_library(csg_platform_win STATIC
    src/common/Types.h
    src/platform/windows/Win32Handles.h
    src/platform/windows/ForegroundProcessResolver.h
    src/platform/windows/ForegroundProcessResolver.cpp
    src/platform/windows/ClipboardListener.h
    src/platform/windows/ClipboardListener.cpp
    src/platform/windows/KeyboardHook.h
    src/platform/windows/KeyboardHook.cpp
)

target_include_directories(csg_platform_win PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(csg_platform_win PUBLIC
    csg_compiler_flags
    user32
    kernel32
    comctl32
)

# Core security/domain library (C++20, independent of Qt widgets)
add_library(csg_core STATIC
    src/common/Constants.h
    src/common/Logger.h
    src/common/Logger.cpp
    src/common/AnalysisWorker.h
    src/common/AnalysisWorker.cpp
    src/clipboard/ClipboardSnapshot.h
    src/clipboard/ClipboardSnapshot.cpp
    src/analysis/Redactor.h
    src/analysis/Redactor.cpp
    src/analysis/RuleEngine.h
    src/analysis/RuleEngine.cpp
    src/analysis/RiskEngine.h
    src/analysis/RiskEngine.cpp
    src/policy/TrustedAppStore.h
    src/policy/TrustedAppStore.cpp
    src/policy/PolicyEngine.h
    src/policy/PolicyEngine.cpp
    src/enforcement/ApprovalToken.h
)

target_include_directories(csg_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(csg_core PUBLIC
    csg_compiler_flags
    csg_platform_win
    bcrypt
)

find_package(Qt6 REQUIRED COMPONENTS Core Sql Widgets)

get_filename_component(CSG_QT6_ROOT "${Qt6_DIR}/../../.." ABSOLUTE)
set(CSG_QT6_BIN_DIR "${CSG_QT6_ROOT}/bin")
set(CSG_QT6_PLUGINS_DIR "${CSG_QT6_ROOT}/plugins")

# SQLite storage + coordinator library (Qt6::Core + Qt6::Sql, no Qt Widgets)
add_library(csg_storage STATIC
    src/storage/Database.h
    src/storage/Database.cpp
    src/storage/EventRepository.h
    src/storage/EventRepository.cpp
    src/enforcement/PasteCoordinator.h
    src/enforcement/PasteCoordinator.cpp
)

target_include_directories(csg_storage PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(csg_storage PUBLIC
    csg_core
    Qt6::Core
    Qt6::Sql
    shell32
    ole32
)

# Main Qt 6 Windows desktop application
add_executable(ClipboardSecurityGuard WIN32
    src/app/main.cpp
    src/app/Application.h
    src/app/Application.cpp
    src/ui/I18n.h
    src/ui/I18n.cpp
    src/ui/Theme.h
    src/ui/TrayController.h
    src/ui/TrayController.cpp
    src/ui/ConfirmationDialog.h
    src/ui/ConfirmationDialog.cpp
    src/ui/HistoryWidget.h
    src/ui/HistoryWidget.cpp
    src/ui/SettingsWindow.h
    src/ui/SettingsWindow.cpp
    src/ui/DashboardWindow.h
    src/ui/DashboardWindow.cpp
    src/ui/GifBannerWidget.h
    src/ui/GifBannerWidget.cpp
    src/ui/ModeSegmentedSwitch.h
    src/ui/ModeSegmentedSwitch.cpp
    packaging/app.manifest
    packaging/app.rc
)

target_link_libraries(ClipboardSecurityGuard PRIVATE
    csg_storage
    Qt6::Widgets
)

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/banners")
    add_custom_command(TARGET ClipboardSecurityGuard POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/banners"
            "$<TARGET_FILE_DIR:ClipboardSecurityGuard>/banners"
        COMMENT "Copying banner GIFs to executable output directory"
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/alerts")
    add_custom_command(TARGET ClipboardSecurityGuard POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/resources/alerts"
            "$<TARGET_FILE_DIR:ClipboardSecurityGuard>/alerts"
        COMMENT "Copying alert GIFs to executable output directory"
    )
endif()

if(CSG_BUILD_PHASE0_SPIKE)
    add_executable(csg_phase0_spike
        src/spike/phase0_main.cpp
    )
    target_link_libraries(csg_phase0_spike PRIVATE
        csg_core
        comctl32
    )
endif()

if(CSG_BUILD_TESTS)
    enable_testing()

    add_executable(csg_phase0_tests
        tests/unit/test_phase0_spike.cpp
    )
    target_link_libraries(csg_phase0_tests PRIVATE
        csg_core
    )
    add_test(NAME phase0_unit_tests COMMAND csg_phase0_tests)

    add_executable(csg_phase0_win32_tests
        tests/windows/test_phase0_win32_integration.cpp
    )
    target_link_libraries(csg_phase0_win32_tests PRIVATE
        csg_core
    )
    add_test(NAME phase0_win32_integration_tests COMMAND csg_phase0_win32_tests)

    add_executable(csg_phase1_tests
        tests/unit/test_phase1_core.cpp
    )
    target_link_libraries(csg_phase1_tests PRIVATE
        csg_core
    )
    add_test(NAME phase1_core_unit_tests COMMAND csg_phase1_tests)

    add_executable(csg_phase2_tests
        tests/unit/test_phase2_detection.cpp
    )
    target_link_libraries(csg_phase2_tests PRIVATE
        csg_core
    )
    add_test(NAME phase2_detection_unit_tests COMMAND csg_phase2_tests)

    add_executable(csg_phase3_tests
        tests/unit/test_phase3_policy_storage.cpp
    )
    target_link_libraries(csg_phase3_tests PRIVATE
        csg_storage
    )
    add_test(NAME phase3_policy_storage_tests COMMAND csg_phase3_tests)
    set_tests_properties(phase3_policy_storage_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CSG_QT6_BIN_DIR};QT_PLUGIN_PATH=set:${CSG_QT6_PLUGINS_DIR}"
    )

    add_executable(csg_phase4_tests
        tests/integration/test_phase4_coordinator.cpp
    )
    target_link_libraries(csg_phase4_tests PRIVATE
        csg_storage
    )
    add_test(NAME phase4_coordinator_integration_tests COMMAND csg_phase4_tests)
    set_tests_properties(phase4_coordinator_integration_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CSG_QT6_BIN_DIR};QT_PLUGIN_PATH=set:${CSG_QT6_PLUGINS_DIR}"
    )

    add_executable(csg_phase6_tests
        tests/integration/test_phase6_security_perf.cpp
    )
    target_link_libraries(csg_phase6_tests PRIVATE
        csg_storage
    )
    add_test(NAME phase6_security_perf_tests COMMAND csg_phase6_tests)
    set_tests_properties(phase6_security_perf_tests PROPERTIES
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:${CSG_QT6_BIN_DIR};QT_PLUGIN_PATH=set:${CSG_QT6_PLUGINS_DIR}"
    )
endif()
