# GS-232B Open Control - rotator controller GUI.
# Copyright (C) 2026 BG5GEB <bg5geb@misakanet.team>
#
# SPDX-License-Identifier: GPL-3.0-only
#
# This program is free software: you can redistribute it and/or modify
# it under the terms of the GNU General Public License as published by
# the Free Software Foundation, version 3 of the License.
#
# This program is distributed in the hope that it will be useful,
# but WITHOUT ANY WARRANTY; without even the implied warranty of
# MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
# GNU General Public License for more details.
#
# You should have received a copy of the GNU General Public License
# along with this program.  If not, see <https://www.gnu.org/licenses/>.

cmake_minimum_required(VERSION 3.21)

project(gs_232b_open_gui VERSION 0.4.2 LANGUAGES C CXX)

add_compile_definitions(GS_232B_OPEN_GUI_VERSION="${PROJECT_VERSION}")

if(WIN32)
    if(NOT MSVC)
        message(FATAL_ERROR "Windows builds require MSVC and a matching Qt MSVC SDK; use scripts/build-windows.sh for Linux cross-builds")
    endif()
    # NOTE: 与 Qt 共享动态 CRT，避免跨模块分配和释放内存时使用不同的堆。
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")
    add_compile_options(/utf-8)
endif()

include(CTest)

set(QT_MAJOR_VERSION "" CACHE STRING "Qt major version to use (5 or 6; empty prefers Qt 5 then falls back to Qt 6)")
if(QT_MAJOR_VERSION STREQUAL "")
    find_package(Qt5 5.15 QUIET COMPONENTS Core)
    if(Qt5_FOUND)
        set(GS232B_QT_VERSION 5)
    else()
        find_package(Qt6 6.5 QUIET COMPONENTS Core)
        if(Qt6_FOUND)
            set(GS232B_QT_VERSION 6)
        else()
            message(FATAL_ERROR "Qt 5.15+ or Qt 6.5+ is required")
        endif()
    endif()
elseif(QT_MAJOR_VERSION STREQUAL "5" OR QT_MAJOR_VERSION STREQUAL "6")
    set(GS232B_QT_VERSION "${QT_MAJOR_VERSION}")
else()
    message(FATAL_ERROR "QT_MAJOR_VERSION must be 5, 6, or empty (got '${QT_MAJOR_VERSION}')")
endif()

if(GS232B_QT_VERSION EQUAL 5)
    set(GS232B_QT_MIN_VERSION 5.15)
    find_package(Qt5 5.15 REQUIRED COMPONENTS Core Widgets LinguistTools Network SerialPort WebSockets)
    include(cmake/Qt5Pdf.cmake)
    include(cmake/Qt5HostTools.cmake)
else()
    set(GS232B_QT_MIN_VERSION 6.5)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets LinguistTools Network Pdf SerialPort WebSockets)
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

add_library(gs232b_targeting STATIC
    MaidenheadLocator.cpp
    MaidenheadLocator.h
    targeting/DxccDatabase.cpp
    targeting/DxccDatabase.h
    targeting/TargetBearing.cpp
    targeting/TargetBearing.h
)
target_compile_features(gs232b_targeting PUBLIC cxx_std_17)
target_include_directories(gs232b_targeting PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_targeting PUBLIC Qt${GS232B_QT_VERSION}::Core)
target_sources(gs232b_targeting PRIVATE targeting/data/dxcc_data.qrc)
configure_file(targeting/data/COPYING
    "${CMAKE_CURRENT_BINARY_DIR}/licenses/country-files-COPYING" COPYONLY)

if(WIN32)
    set(VIRTUAL_SERIAL_PLATFORM_SOURCE virtual_serial/VirtualSerialEndpoint_win.cpp)
elseif(UNIX)
    set(VIRTUAL_SERIAL_PLATFORM_SOURCE virtual_serial/VirtualSerialEndpoint_posix.cpp)
else()
    message(FATAL_ERROR "Virtual serial is supported on Windows, macOS, and Linux")
endif()

add_library(gs232b_virtual_serial STATIC
    virtual_serial/CrDelimitedBuffer.cpp
    virtual_serial/CrDelimitedBuffer.h
    virtual_serial/VirtualSerialBridge.cpp
    virtual_serial/VirtualSerialBridge.h
    virtual_serial/VirtualSerialEndpoint.h
    ${VIRTUAL_SERIAL_PLATFORM_SOURCE}
)
target_compile_features(gs232b_virtual_serial PUBLIC cxx_std_17)
target_include_directories(gs232b_virtual_serial PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_virtual_serial PUBLIC Qt${GS232B_QT_VERSION}::Core)
if(WIN32)
    target_link_libraries(gs232b_virtual_serial PRIVATE Qt${GS232B_QT_VERSION}::SerialPort)
endif()

add_library(gs232b_n1mm STATIC
    n1mm/N1mmProtocol.cpp
    n1mm/N1mmProtocol.h
    n1mm/N1mmController.cpp
    n1mm/N1mmController.h
)
target_compile_features(gs232b_n1mm PUBLIC cxx_std_17)
target_include_directories(gs232b_n1mm PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_n1mm PUBLIC Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Network)

add_library(gs232b_gridtracker STATIC
    gridtracker/GridTrackerProtocol.cpp
    gridtracker/GridTrackerProtocol.h
    gridtracker/GridTrackerController.cpp
    gridtracker/GridTrackerController.h
)
target_compile_features(gs232b_gridtracker PUBLIC cxx_std_17)
target_include_directories(gs232b_gridtracker PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_gridtracker PUBLIC Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Network)

add_library(gs232b_wsjtx STATIC
    wsjtx/WsjtXProtocol.cpp
    wsjtx/WsjtXProtocol.h
    wsjtx/WsjtXController.cpp
    wsjtx/WsjtXController.h
)
target_compile_features(gs232b_wsjtx PUBLIC cxx_std_17)
target_include_directories(gs232b_wsjtx PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_wsjtx PUBLIC Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Network gs232b_targeting)

add_library(gs232b_hamalert STATIC
    hamalert/HamAlertProtocol.cpp
    hamalert/HamAlertProtocol.h
    hamalert/HamAlertController.cpp
    hamalert/HamAlertController.h
)
target_compile_features(gs232b_hamalert PUBLIC cxx_std_17)
target_include_directories(gs232b_hamalert PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_hamalert PUBLIC Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Network)

add_library(gs232b_wind_protection STATIC
    weather/WindProtectionController.cpp
    weather/WindProtectionController.h
)
target_compile_features(gs232b_wind_protection PUBLIC cxx_std_17)
target_include_directories(gs232b_wind_protection PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(gs232b_wind_protection PUBLIC Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Network gs232b_targeting)

set(GUI_SOURCES
    AntennaGainDialog.cpp
    AntennaGainDialog.h
    AppSettings.cpp
    AppSettings.h
    AnglePresets.cpp
    AnglePresets.h
    AzimuthScale.h
    AzimuthOffsetDialog.cpp
    AzimuthOffsetDialog.h
    CalibrationDialog.cpp
    CalibrationDialog.h
    CommandLog.cpp
    CommandLog.h
    CommunicationProtocol.cpp
    CommunicationProtocol.h
    MainWindow.cpp
    MainWindowView.cpp
    MainWindowConnection.cpp
    MainWindowCalibration.cpp
    MainWindowNetworkAddresses.cpp
    MainWindowN1mm.cpp
    MainWindowGridTracker.cpp
    MainWindowWsjtX.cpp
    MainWindowHamAlert.cpp
    MainWindowRotorModel.cpp
    MainWindowSpeed.cpp
    MainWindow.h
    NetworkAddresses.cpp
    NetworkAddresses.h
    n1mm/N1mmNameDialog.cpp
    n1mm/N1mmNameDialog.h
    hamalert/HamAlertSettingsDialog.cpp
    hamalert/HamAlertSettingsDialog.h
    ConnectionDialog.cpp
    ConnectionDialog.h
    ControlPanel.cpp
    ControlPanelMotion.cpp
    ControlPanel.h
    MotionButtons.cpp
    MotionButtons.h
    Compass.cpp
    Compass.h
    CompassLayout.h
    GreatCircleMap.cpp
    GreatCircleMap.h
    GreatCircleMapPalette.h
    SolarTerminator.cpp
    SolarTerminator.h
    ConsolePanel.cpp
    ConsolePanel.h
    RotorModelDialog.cpp
    RotorModelDialog.h
    StationGridDialog.cpp
    StationGridDialog.h
    FaultStatusMonitor.cpp
    FaultStatusMonitor.h
    FaultStatusPanel.cpp
    FaultStatusPanel.h
    WifiProvisioningDialog.cpp
    WifiProvisioningDialog.h
    ManagementKeyDialog.cpp
    ManagementKeyDialog.h
    PasswordChangeDialog.cpp
    PasswordChangeDialog.h
    weather/WindDirectionOffsetDialog.cpp
    weather/WindDirectionOffsetDialog.h
    weather/WindProtectionIdleDialog.cpp
    weather/WindProtectionIdleDialog.h
    weather/WindWeatherSettingsDialog.cpp
    weather/WindWeatherSettingsDialog.h
    NetworkPortConfigDialog.cpp
    NetworkPortConfigDialog.h
    FirmwareUpgradeDialog.cpp
    FirmwareUpgradeDialog.h
)

add_executable(gs_232b_open_gui main.cpp ${GUI_SOURCES})

target_sources(gs_232b_open_gui PRIVATE assets/branding.qrc)
if(WIN32)
    target_sources(gs_232b_open_gui PRIVATE assets/app.rc)
    target_include_directories(gs_232b_open_gui PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/assets")
elseif(APPLE)
    set_target_properties(gs_232b_open_gui PROPERTIES
        MACOSX_BUNDLE TRUE
        OUTPUT_NAME "GS-232B Open Control"
        MACOSX_BUNDLE_BUNDLE_NAME "GS-232B Open Control"
        MACOSX_BUNDLE_GUI_IDENTIFIER "team.misakanet.gs232b-open-gui"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_ICON_FILE "AppIcon.icns"
        MACOSX_BUNDLE_INFO_STRING "GS-232B Open Control ${PROJECT_VERSION}"
        MACOSX_BUNDLE_COPYRIGHT "Copyright (C) 2026 BG5GEB"
    )
endif()

target_compile_features(gs_232b_open_gui PRIVATE cxx_std_17)

target_link_libraries(gs_232b_open_gui
    PRIVATE
        Qt${GS232B_QT_VERSION}::Widgets
        Qt${GS232B_QT_VERSION}::Network
        Qt${GS232B_QT_VERSION}::Pdf
        Qt${GS232B_QT_VERSION}::SerialPort
        Qt${GS232B_QT_VERSION}::WebSockets
        gs232b_virtual_serial
        gs232b_targeting
        gs232b_n1mm
        gs232b_gridtracker
        gs232b_wsjtx
        gs232b_hamalert
        gs232b_wind_protection
)

if(BUILD_TESTING)
    find_package(Qt${GS232B_QT_VERSION} ${GS232B_QT_MIN_VERSION} REQUIRED COMPONENTS Test)
    add_executable(wind_protection_tests tests/WindProtectionTests.cpp)
    target_link_libraries(wind_protection_tests PRIVATE gs232b_wind_protection Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME wind_protection_tests COMMAND wind_protection_tests)

    add_executable(wsjtx_tests tests/WsjtXTests.cpp)
    target_link_libraries(wsjtx_tests PRIVATE gs232b_wsjtx Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME wsjtx_tests COMMAND wsjtx_tests)
    set_tests_properties(wsjtx_tests PROPERTIES RESOURCE_LOCK wsjtx_udp_port)

    add_executable(hamalert_tests tests/HamAlertTests.cpp)
    target_link_libraries(hamalert_tests PRIVATE gs232b_hamalert Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME hamalert_tests COMMAND hamalert_tests)

    add_executable(network_addresses_tests
        tests/NetworkAddressesTests.cpp
        NetworkAddresses.cpp
        NetworkAddresses.h
    )
    target_compile_features(network_addresses_tests PRIVATE cxx_std_17)
    target_include_directories(network_addresses_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(network_addresses_tests PRIVATE Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME network_addresses_tests COMMAND network_addresses_tests)

    add_executable(app_settings_tests
        tests/AppSettingsTests.cpp
        AppSettings.cpp
        AppSettings.h
    )
    target_compile_features(app_settings_tests PRIVATE cxx_std_17)
    target_include_directories(app_settings_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(app_settings_tests PRIVATE gs232b_targeting gs232b_n1mm Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME app_settings_tests COMMAND app_settings_tests)

    add_executable(n1mm_tests tests/N1mmTests.cpp)
    target_link_libraries(n1mm_tests PRIVATE gs232b_n1mm Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME n1mm_tests COMMAND n1mm_tests)

    add_executable(n1mm_connection_tests tests/N1mmConnectionTests.cpp ${GUI_SOURCES})
    target_link_libraries(n1mm_connection_tests PRIVATE
        Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test
        gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx
        gs232b_wind_protection gs232b_hamalert)
    add_test(NAME n1mm_connection_tests COMMAND n1mm_connection_tests)
    set_tests_properties(n1mm_connection_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        RESOURCE_LOCK n1mm_udp_ports)
    set_tests_properties(n1mm_tests PROPERTIES RESOURCE_LOCK n1mm_udp_ports)

    add_executable(gridtracker_tests tests/GridTrackerTests.cpp)
    target_link_libraries(gridtracker_tests PRIVATE gs232b_gridtracker Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME gridtracker_tests COMMAND gridtracker_tests)

    add_executable(gridtracker_connection_tests tests/GridTrackerConnectionTests.cpp ${GUI_SOURCES})
    target_link_libraries(gridtracker_connection_tests PRIVATE
        Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test
        gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx
        gs232b_wind_protection gs232b_hamalert)
    add_test(NAME gridtracker_connection_tests COMMAND gridtracker_connection_tests)
    set_tests_properties(gridtracker_tests PROPERTIES RESOURCE_LOCK gridtracker_udp_ports)
    set_tests_properties(gridtracker_connection_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        RESOURCE_LOCK "gridtracker_udp_ports;n1mm_udp_ports")

    add_executable(great_circle_map_tests
        tests/GreatCircleMapTests.cpp
        GreatCircleMap.cpp
        GreatCircleMap.h
    )
    target_compile_features(great_circle_map_tests PRIVATE cxx_std_17)
    target_include_directories(great_circle_map_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(great_circle_map_tests PRIVATE gs232b_targeting Qt${GS232B_QT_VERSION}::Gui Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME great_circle_map_tests COMMAND great_circle_map_tests)
    set_tests_properties(great_circle_map_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(solar_terminator_tests
        tests/SolarTerminatorTests.cpp
        SolarTerminator.cpp
        SolarTerminator.h
    )
    target_compile_features(solar_terminator_tests PRIVATE cxx_std_17)
    target_include_directories(solar_terminator_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(solar_terminator_tests PRIVATE Qt${GS232B_QT_VERSION}::Gui Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME solar_terminator_tests COMMAND solar_terminator_tests)
    set_tests_properties(solar_terminator_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(target_bearing_tests tests/TargetBearingTests.cpp)
    target_link_libraries(target_bearing_tests PRIVATE gs232b_targeting Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME target_bearing_tests COMMAND target_bearing_tests)

    add_executable(target_control_tests
        tests/TargetControlTests.cpp
        AnglePresets.cpp AnglePresets.h
        ControlPanel.cpp ControlPanel.h
        ControlPanelMotion.cpp
        MotionButtons.cpp MotionButtons.h
        AppSettings.cpp AppSettings.h
        Compass.cpp Compass.h
        SolarTerminator.cpp SolarTerminator.h
        GreatCircleMap.cpp GreatCircleMap.h
        weather/WindDirectionOffsetDialog.cpp weather/WindDirectionOffsetDialog.h
    )
    target_link_libraries(target_control_tests PRIVATE
        gs232b_targeting gs232b_n1mm Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME target_control_tests COMMAND target_control_tests)
    set_tests_properties(target_control_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(angle_compensation_tests
        tests/AngleCompensationTests.cpp
        AnglePresets.cpp AnglePresets.h
        ControlPanel.cpp ControlPanel.h
        ControlPanelMotion.cpp
        MotionButtons.cpp MotionButtons.h
        AppSettings.cpp AppSettings.h
        AzimuthScale.h
        Compass.cpp Compass.h
        SolarTerminator.cpp SolarTerminator.h
        GreatCircleMap.cpp GreatCircleMap.h
    )
    target_link_libraries(angle_compensation_tests PRIVATE
        gs232b_targeting gs232b_n1mm Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME angle_compensation_tests COMMAND angle_compensation_tests)
    set_tests_properties(angle_compensation_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(shortest_path_tests
        tests/ShortestPathTests.cpp
        AnglePresets.cpp AnglePresets.h
        ControlPanel.cpp ControlPanel.h
        ControlPanelMotion.cpp
        MotionButtons.cpp MotionButtons.h
        AppSettings.cpp AppSettings.h
        Compass.cpp Compass.h
        SolarTerminator.cpp SolarTerminator.h
        GreatCircleMap.cpp GreatCircleMap.h
    )
    target_link_libraries(shortest_path_tests PRIVATE
        gs232b_targeting gs232b_n1mm Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME shortest_path_tests COMMAND shortest_path_tests)
    set_tests_properties(shortest_path_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(motion_control_tests
        tests/MotionControlTests.cpp
        AnglePresets.cpp AnglePresets.h
        ControlPanel.cpp ControlPanel.h ControlPanelMotion.cpp
        MotionButtons.cpp MotionButtons.h
        AppSettings.cpp AppSettings.h
        Compass.cpp Compass.h
        SolarTerminator.cpp SolarTerminator.h
        GreatCircleMap.cpp GreatCircleMap.h
    )
    target_link_libraries(motion_control_tests PRIVATE
        gs232b_targeting gs232b_n1mm Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME motion_control_tests COMMAND motion_control_tests)
    set_tests_properties(motion_control_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(motion_connection_tests tests/MotionConnectionTests.cpp ${GUI_SOURCES})
    target_link_libraries(motion_connection_tests PRIVATE
        Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test
        gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx
        gs232b_wind_protection gs232b_hamalert)
    add_test(NAME motion_connection_tests COMMAND motion_connection_tests)
    set_tests_properties(motion_connection_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(wind_protection_idle_tests tests/WindProtectionIdleTests.cpp ${GUI_SOURCES})
    target_link_libraries(wind_protection_idle_tests PRIVATE
        Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test
        gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx
        gs232b_wind_protection gs232b_hamalert)
    add_test(NAME wind_protection_idle_tests COMMAND wind_protection_idle_tests)
    set_tests_properties(wind_protection_idle_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

    add_executable(command_log_tests
        tests/CommandLogTests.cpp
        CommandLog.cpp
        CommandLog.h
    )
    target_compile_features(command_log_tests PRIVATE cxx_std_17)
    target_include_directories(command_log_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(command_log_tests PRIVATE Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME command_log_tests COMMAND command_log_tests)

    add_executable(virtual_serial_tests
        tests/VirtualSerialTests.cpp
    )
    target_compile_features(virtual_serial_tests PRIVATE cxx_std_17)
    target_link_libraries(virtual_serial_tests
        PRIVATE
            gs232b_virtual_serial
            Qt${GS232B_QT_VERSION}::Test
    )
    add_test(NAME virtual_serial_tests COMMAND virtual_serial_tests)

    add_executable(fault_status_tests
        tests/FaultStatusMonitorTests.cpp
        FaultStatusMonitor.cpp
        FaultStatusMonitor.h
    )
    target_compile_features(fault_status_tests PRIVATE cxx_std_17)
    target_include_directories(fault_status_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(fault_status_tests PRIVATE Qt${GS232B_QT_VERSION}::Core Qt${GS232B_QT_VERSION}::Test)
    add_test(NAME fault_status_tests COMMAND fault_status_tests)

    add_executable(rotor_model_connection_tests
        tests/RotorModelConnectionTests.cpp
        ${GUI_SOURCES}
    )
    target_compile_features(rotor_model_connection_tests PRIVATE cxx_std_17)
    target_include_directories(rotor_model_connection_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(rotor_model_connection_tests
        PRIVATE Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx gs232b_wind_protection gs232b_hamalert
    )
    add_test(NAME rotor_model_connection_tests COMMAND rotor_model_connection_tests)
    set_tests_properties(rotor_model_connection_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(ap_provisioning_connection_tests
        tests/ApProvisioningConnectionTests.cpp
        ${GUI_SOURCES}
    )
    target_compile_features(ap_provisioning_connection_tests PRIVATE cxx_std_17)
    target_include_directories(ap_provisioning_connection_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(ap_provisioning_connection_tests
        PRIVATE Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx gs232b_wind_protection gs232b_hamalert
    )
    add_test(NAME ap_provisioning_connection_tests COMMAND ap_provisioning_connection_tests)
    set_tests_properties(ap_provisioning_connection_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )

    add_executable(virtual_serial_connection_tests
        tests/VirtualSerialConnectionTests.cpp
        ${GUI_SOURCES}
    )
    target_compile_features(virtual_serial_connection_tests PRIVATE cxx_std_17)
    target_include_directories(virtual_serial_connection_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(virtual_serial_connection_tests
        PRIVATE Qt${GS232B_QT_VERSION}::Widgets Qt${GS232B_QT_VERSION}::Network Qt${GS232B_QT_VERSION}::Pdf Qt${GS232B_QT_VERSION}::SerialPort Qt${GS232B_QT_VERSION}::WebSockets Qt${GS232B_QT_VERSION}::Test gs232b_virtual_serial gs232b_targeting gs232b_n1mm gs232b_gridtracker gs232b_wsjtx gs232b_wind_protection gs232b_hamalert
    )
    add_test(NAME virtual_serial_connection_tests COMMAND virtual_serial_connection_tests)
    set_tests_properties(virtual_serial_connection_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
    )
endif()

if(GS232B_QT_VERSION EQUAL 5)
    qt5_add_translation(APP_TRANSLATIONS translations/gs_232b_open_gui_zh_CN.ts)
else()
    qt6_add_translation(APP_TRANSLATIONS translations/gs_232b_open_gui_zh_CN.ts)
endif()
configure_file(translations/i18n.qrc.in i18n.qrc @ONLY)
target_sources(gs_232b_open_gui PRIVATE ${APP_TRANSLATIONS} "${CMAKE_CURRENT_BINARY_DIR}/i18n.qrc")
