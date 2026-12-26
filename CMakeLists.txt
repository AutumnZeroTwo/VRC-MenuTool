cmake_minimum_required(VERSION 3.20)

project(VRC-MenuTool VERSION 1.1.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Qml Svg Network Widgets PrintSupport Concurrent Multimedia Sql)

# openvr 头文件（BSD）：只用到结构定义，实际调用走运行时动态加载
set(OPENVR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/openvr" CACHE PATH "Directory containing openvr.h")
if(NOT EXISTS "${OPENVR_DIR}/openvr.h")
    set(OPENVR_DIR "${CMAKE_BINARY_DIR}/openvr")
    file(MAKE_DIRECTORY "${OPENVR_DIR}")
    file(DOWNLOAD "https://raw.githubusercontent.com/ValveSoftware/openvr/v2.15.6/headers/openvr.h"
        "${OPENVR_DIR}/openvr.h" TLS_VERIFY ON
        EXPECTED_HASH SHA256=1e6ed57199896cc1f7c5484e50fa18955e97be15be690beb28d998c877ead7fd)
endif()

# FluentUI：外部源码目录（与 02VRChatTool 同级）
set(FLUENTUI_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../FluentUI" CACHE PATH "FluentUI source directory")
if(NOT EXISTS ${FLUENTUI_DIR}/CMakeLists.txt)
    message(FATAL_ERROR "找不到 FluentUI：${FLUENTUI_DIR}")
endif()
set(FLUENTUI_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(FLUENTUI_QML_PLUGIN_DIRECTORY ${CMAKE_BINARY_DIR}/qml/FluentUI CACHE PATH "" FORCE)
add_subdirectory(${FLUENTUI_DIR} ${CMAKE_BINARY_DIR}/fluentui)

set(MENU_RESOURCES resources.qrc)
set(MENU_RC windows.rc)
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/assets/VRC-MenuTool.ico")
    set(art "${CMAKE_CURRENT_BINARY_DIR}/art")
    foreach(input resources.qrc windows.rc assets/VRC-MenuTool.svg qml/Main.qml qml/MainWindow.qml qml/SettingsWindow.qml)
        configure_file("${input}" "${art}/${input}" COPYONLY)
        list(APPEND art_inputs "${art}/${input}")
    endforeach()
    add_executable(MenuResourceBuilder src/tools/GenerateResources.cpp)
    target_link_libraries(MenuResourceBuilder PRIVATE Qt6::Gui Qt6::Svg)
    set(MENU_RESOURCES "${art}/qrc_resources.cpp")
    set(MENU_RC "${art}/windows.rc")
    add_custom_command(OUTPUT "${MENU_RESOURCES}" "${art}/assets/VRC-MenuTool.ico"
        COMMAND ${CMAKE_COMMAND} -E env "QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts" $<TARGET_FILE:MenuResourceBuilder> -platform offscreen
        COMMAND Qt6::rcc --name resources -o qrc_resources.cpp resources.qrc
        WORKING_DIRECTORY "${art}"
        DEPENDS MenuResourceBuilder ${art_inputs}
        VERBATIM)
    add_custom_target(MenuArt DEPENDS "${MENU_RESOURCES}")
    set_property(SOURCE "${MENU_RC}" PROPERTY OBJECT_DEPENDS "${art}/assets/VRC-MenuTool.ico")
else()
    set_property(SOURCE windows.rc PROPERTY OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/VRC-MenuTool.ico")
endif()

set(MENU_SOURCES
    src/network/UpdateChecker.cpp
    src/network/UpdateChecker.h
    src/storage/AvatarBindings.cpp
    src/storage/AvatarBindings.h
    src/platform/SingleInstance.h
    src/app/TrayController.cpp
    src/app/TrayController.h
    src/network/OscQuery.cpp
    src/network/OscQuery.h
    src/network/OscReceiver.h
    src/network/OscReceiver.cpp
    src/network/OscSender.h
    src/network/OscSender.cpp
    src/menu/MenuText.h
    src/menu/MenuText.cpp
    src/menu/MenuModel.h
    src/storage/MenuExports.h
    src/storage/MenuExports.cpp
    src/storage/MenuLibrary.cpp
    src/storage/MenuLibrary.h
    src/storage/MenuPackage.h
    src/storage/MenuPackage.cpp
    src/menu/MenuModel.cpp
    src/menu/MenuNavigator.h
    src/menu/MenuNavigator.cpp
    src/platform/ClickThrough.h
    src/platform/ClickThrough.cpp
    src/menu/RadialMenu.h
    src/menu/RadialMenu.cpp
    src/platform/WindowPlacement.h
    src/platform/WindowPlacement.cpp
    src/app/AppSettings.h
    src/app/AppSettings.cpp
    src/app/Launcher.cpp
    src/input/GlobalHotkey.h
    src/input/GlobalHotkey.cpp
    src/audio/SoundPlayer.h
    src/audio/SoundPlayer.cpp
    src/vr/OpenVrApi.h
    src/vr/OpenVrApi.cpp
    src/vr/VrOverlay.h
    src/vr/VrOverlay.cpp
    ${MENU_RESOURCES}
)

qt_add_executable(MenuWatcher WIN32 src/platform/FollowWatcher.cpp)
target_link_libraries(MenuWatcher PRIVATE Qt6::Core)
set_target_properties(MenuWatcher PROPERTIES OUTPUT_NAME VRC-MenuTool-Watcher
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
add_custom_command(TARGET MenuWatcher POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:MenuWatcher>" -P "${CMAKE_CURRENT_SOURCE_DIR}/DesktopIntegrity.cmake")
qt_add_executable(${PROJECT_NAME} main.cpp ${MENU_RC} ${MENU_SOURCES})

function(configure_menu target)
    if(TARGET MenuArt)
        add_dependencies(${target} MenuArt)
        target_include_directories(${target} PRIVATE "${art}")
    endif()
    target_include_directories(${target} PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${OPENVR_DIR}
    )

    # 让 openvr.h 的 VR_INTERFACE 变成纯 extern "C"，由 OpenVrApi.cpp 自行转发到 dll
    target_compile_definitions(${target} PRIVATE OPENVR_BUILD_STATIC MENU_VERSION="${PROJECT_VERSION}")

    target_link_libraries(${target} PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::Qml
        Qt6::Svg
        Qt6::Network
        Qt6::Sql
        z
        Qt6::Widgets
        Qt6::PrintSupport
        Qt6::Concurrent
        Qt6::Multimedia
        shell32
        d3d11
        dxgi
        fluentuiplugin
    )
endfunction()
configure_menu(${PROJECT_NAME})
add_dependencies(${PROJECT_NAME} MenuWatcher)
set(menu_copy copy_directory)
if(CMAKE_VERSION VERSION_GREATER_EQUAL 3.26)
    set(menu_copy copy_directory_if_different)
endif()
add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:${PROJECT_NAME}>" -P "${CMAKE_CURRENT_SOURCE_DIR}/DesktopIntegrity.cmake"
    COMMAND ${CMAKE_COMMAND} -E ${menu_copy} "${FLUENTUI_QML_PLUGIN_DIRECTORY}" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/qml/FluentUI"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::Sql>" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${PROJECT_NAME}>/sqldrivers"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QSQLiteDriverPlugin>" "$<TARGET_FILE_DIR:${PROJECT_NAME}>/sqldrivers"
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
    WIN32_EXECUTABLE ON
)

# Allow a side-by-side build while the previous Windows executable is open.
if(VRCHATTOOL_OUTPUT_NAME)
    set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "${VRCHATTOOL_OUTPUT_NAME}")
endif()

option(VRCHATTOOL_TESTS "Build offline menu integration tests" OFF)
if(VRCHATTOOL_TESTS)
    enable_testing()
    find_package(Qt6 REQUIRED COMPONENTS Test)
    add_executable(MenuTests tests/MenuTests.cpp ${MENU_SOURCES})
    configure_menu(MenuTests)
    add_custom_command(TARGET MenuTests POST_BUILD
        COMMAND ${CMAKE_COMMAND} "-DPROGRAM=$<TARGET_FILE:MenuTests>" -P "${CMAKE_CURRENT_SOURCE_DIR}/DesktopIntegrity.cmake")
    target_link_libraries(MenuTests PRIVATE Qt6::Test)
    add_test(NAME MenuTests COMMAND MenuTests -o menu-tests.txt,txt)
    set_tests_properties(MenuTests PROPERTIES ENVIRONMENT
        "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=Basic;QT_QPA_FONTDIR=$ENV{WINDIR}/Fonts")
    if(NOT TARGET MenuArt)
        set_property(TEST MenuTests APPEND PROPERTY ENVIRONMENT
            "MENU_ORIGINAL_ASSETS=${CMAKE_CURRENT_SOURCE_DIR}/assets")
    endif()
endif()
