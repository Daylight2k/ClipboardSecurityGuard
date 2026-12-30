cmake_minimum_required(VERSION 3.25)

if(POLICY CMP0141)
    cmake_policy(SET CMP0141 NEW)
endif()

project(ClipboardSecurityGuard
    VERSION 1.0.2
    DESCRIPTION "Lightweight local-only Windows clipboard privacy guard"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)

option(CSG_BUILD_TESTS "Build automated tests" OFF)

if(NOT WIN32)
    message(FATAL_ERROR "ClipboardSecurityGuard targets Windows x64 (Win32 API).")
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets)

# ------------------------------------------------------------------------------
# Reusable core + Win32 clipboard library (no SQLite, no keyboard hook)
# ------------------------------------------------------------------------------
add_library(csg_core STATIC
    src/common/Types.h
    src/platform/windows/Win32Handles.h
    src/platform/windows/ClipboardListener.h
    src/platform/windows/ClipboardListener.cpp
    src/core/ContentGuardEngine.h
    src/core/ContentGuardEngine.cpp
    src/core/SettingsStore.h
    src/core/SettingsStore.cpp
    src/core/CopyGuardController.h
    src/core/CopyGuardController.cpp
)

target_include_directories(csg_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_compile_definitions(csg_core PUBLIC
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

target_link_libraries(csg_core PUBLIC
    Qt6::Core
    user32
    shell32
    ole32
)

if(MSVC)
    target_compile_options(csg_core PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
endif()

# ------------------------------------------------------------------------------
# Main Desktop Application (Qt 6 Widgets + Win32)
# ------------------------------------------------------------------------------
add_executable(ClipboardSecurityGuard WIN32
    src/app/main.cpp
    src/app/Application.h
    src/app/Application.cpp
    src/ui/I18n.h
    src/ui/I18n.cpp
    src/ui/Theme.h
    src/ui/ToggleSwitch.h
    src/ui/ToggleSwitch.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    src/ui/AlertDialog.h
    src/ui/AlertDialog.cpp
    src/ui/TrayController.h
    src/ui/TrayController.cpp
    packaging/app.rc
    packaging/app.manifest
)

set_source_files_properties(packaging/app.rc PROPERTIES
    OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/app.ico"
)

target_link_libraries(ClipboardSecurityGuard PRIVATE
    csg_core
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    dwmapi
)

if(MSVC)
    target_compile_options(ClipboardSecurityGuard PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
endif()

add_custom_command(TARGET ClipboardSecurityGuard POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/status"
        "$<TARGET_FILE_DIR:ClipboardSecurityGuard>/status"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/alerts"
        "$<TARGET_FILE_DIR:ClipboardSecurityGuard>/alerts"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/resources/icons"
        "$<TARGET_FILE_DIR:ClipboardSecurityGuard>/icons"
    COMMENT "Copying status GIFs, alert GIFs, and app icons next to executable"
)

# ------------------------------------------------------------------------------
# Automated Tests
# ------------------------------------------------------------------------------
if(CSG_BUILD_TESTS)
    enable_testing()

    add_executable(csg_tests
        tests/test_content_guard.cpp
    )
    target_link_libraries(csg_tests PRIVATE csg_core Qt6::Core)
    if(MSVC)
        target_compile_options(csg_tests PRIVATE /W4 /permissive- /Zc:__cplusplus /utf-8)
    endif()
    add_test(NAME content_guard_tests COMMAND csg_tests)
endif()
