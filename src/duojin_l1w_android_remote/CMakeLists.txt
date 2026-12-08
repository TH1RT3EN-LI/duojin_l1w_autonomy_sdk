cmake_minimum_required(VERSION 3.21)

project(duojin_l1w_android_remote VERSION 0.9.8 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Concurrent
    Gui
    Multimedia
    Network
    OpenGL
    Qml
    Quick
    QuickControls2
)

qt_standard_project_setup(REQUIRES 6.8)

option(PILOT_UI_TESTS "Build the offline Qt Quick UI test runner instead of the application" OFF)
if(PILOT_UI_TESTS AND ANDROID)
    message(FATAL_ERROR "PILOT_UI_TESTS is host-only; it must not be packaged in an APK")
endif()

if(Qt6_VERSION VERSION_GREATER_EQUAL 6.8)
    qt_policy(SET QTP0001 NEW)
    qt_policy(SET QTP0002 NEW)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(duojin_l1w_remote
    main.cpp
    platformbridge.cpp
    platformbridge.h
    remotecontroller.cpp
    remotecontroller.h
)

set_source_files_properties(qml/RemoteTheme.qml qml/PilotPreferences.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(duojin_l1w_remote
    URI DuoJin.L1W.Remote
    VERSION 1.0
    DEPENDENCIES QtQuick QtMultimedia
    OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/DuoJin/L1W/Remote"
    QML_FILES
        qml/Main.qml
        qml/RemoteTheme.qml
        qml/VideoPanel.qml
        qml/HoldActionButton.qml
        qml/PilotActionPanel.qml
        qml/PilotAlertPanel.qml
        qml/PilotApp.qml
        qml/PilotArmOperation.qml
        qml/PilotArmCollisionStatus.qml
        qml/PilotArmActionPanel.qml
        qml/PilotArmVideoPanel.qml
        qml/PilotArmGripperPanel.qml
        qml/PilotArmMetrics.qml
        qml/PilotArmJointTelemetry.qml
        qml/PilotBattery.qml
        qml/PilotA1zBattery.qml
        qml/PilotBatteryTrigger.qml
        qml/PilotBatteryBox.qml
        qml/PilotButton.qml
        qml/PilotCameraSettings.qml
        qml/PilotCameraPanel.qml
        qml/PilotConnection.qml
        qml/PilotDrawer.qml
        qml/PilotField.qml
        qml/PilotFooter.qml
        qml/PilotHeader.qml
        qml/PilotHealth.qml
        qml/PilotHome.qml
        qml/PilotManagement.qml
        qml/PilotMap.qml
        qml/PilotMapLibrary.qml
        qml/PilotOperation.qml
        qml/PilotPreferences.qml
        qml/PilotRow.qml
        qml/PilotSavePanel.qml
        qml/PilotSession.qml
        qml/PilotSettings.qml
        qml/PilotSpeedPanel.qml
        qml/PilotStickDiagram.qml
        qml/PilotTaskCard.qml
        qml/PilotText.qml
        qml/PilotTool.qml
        qml/ThemedMapViewport.qml
    RESOURCES
        qml/assets/pilot/speaker.svg
        qml/assets/pilot/speaker-day.svg
        qml/assets/pilot/arm-poses/zero.png
        qml/assets/pilot/arm-poses/take.png
        qml/assets/pilot/arm-poses/bow.png
        qml/assets/pilot/arm-poses/salute.png
        qml/assets/pilot/arm-poses/wave_l.png
        qml/assets/pilot/arm-poses/wave_r.png
        qml/assets/pilot/arm-poses/reach.png
        qml/assets/connection/eye-night.svg
        qml/assets/connection/eye-day.svg
        qml/assets/connection/eye-off-night.svg
        qml/assets/connection/eye-off-day.svg
        qml/assets/connection/connected-night.svg
        qml/assets/connection/connected-day.svg
        qml/assets/connection/unhealthy-night.svg
        qml/assets/connection/unhealthy-day.svg
        qml/assets/connection/disconnected-night.svg
        qml/assets/connection/disconnected-day.svg
        qml/assets/pilot/a1z-reference-silhouette.png
        qml/assets/pilot/bolt-night.svg
        qml/assets/pilot/bolt-day.svg
        qml/assets/pilot/gripper.svg
        qml/assets/pilot/gripper-day.svg
        qml/assets/pilot/camera.svg
        qml/assets/pilot/camera-day.svg
        qml/assets/pilot/map.svg
        qml/assets/pilot/actions.svg
        qml/assets/pilot/actions-day.svg
        qml/assets/pilot/mode-position.svg
        qml/assets/pilot/mode-position-day.svg
        qml/assets/pilot/mode-unknown.svg
        qml/assets/pilot/mode-unknown-day.svg
        qml/assets/pilot/gravity.svg
        qml/assets/pilot/gravity-day.svg
        qml/assets/pilot/restart.svg
        qml/assets/pilot/restart-day.svg
        qml/assets/pilot/speed.svg
        qml/assets/pilot/speed-day.svg
        qml/assets/pilot/home.svg
        qml/assets/pilot/health.svg
        qml/assets/pilot/settings.svg
        qml/assets/pilot/home-day.svg
        qml/assets/pilot/map-day.svg
        qml/assets/pilot/health-day.svg
        qml/assets/pilot/settings-day.svg
        qml/assets/pilot/expand.svg
        qml/assets/pilot/expand-day.svg
        qml/assets/pilot/triangle-down.svg
        qml/assets/pilot/triangle-down-day.svg
        qml/assets/pilot/arrow-up.svg
        qml/assets/pilot/arrow-up-day.svg
        qml/assets/pilot/stop.svg
        qml/assets/pilot/sun.svg
        qml/assets/pilot/sun-day.svg
        qml/assets/pilot/moon.svg
        qml/assets/pilot/moon-day.svg
        qml/assets/pilot/stick-move.svg
        qml/assets/pilot/stick-move-day.svg
        qml/assets/pilot/stick-turn.svg
        qml/assets/pilot/stick-turn-day.svg
        qml/assets/pilot/thumbstick.png
        qml/assets/action-poses/l1w-action-poses.png
        qml/assets/actions/action-motion.svg
        qml/assets/branding/duojin-logo-dark.svg
        qml/assets/branding/duojin-logo-light.svg
        qml/assets/branding/l1w-home-robot.png
        qml/assets/branding/l1w-a1z-home-robot.png
        qml/assets/dog-controller-actions/crawl.png
        qml/assets/dog-controller-actions/crawl-day.png
        qml/assets/dog-controller-actions/lock.png
        qml/assets/dog-controller-actions/lock-day.png
        qml/assets/dog-controller-actions/stand.png
        qml/assets/dog-controller-actions/stand-day.png
        qml/assets/dog-controller-actions/stay.png
        qml/assets/dog-controller-actions/stay-day.png
        qml/assets/camera/camera-depth.svg
        qml/assets/camera/camera-ir1.svg
        qml/assets/camera/camera-ir2.svg
        qml/assets/camera/camera-rgb.svg
        qml/assets/navigation/nav-map.svg
        qml/assets/navigation/nav-map-active.svg
        qml/assets/navigation/nav-navigation.svg
        qml/assets/navigation/nav-navigation-active.svg
        qml/assets/navigation/nav-expand.svg
        qml/assets/navigation/nav-remote.svg
        qml/assets/navigation/nav-remote-active.svg
        qml/assets/navigation/nav-settings.svg
        qml/assets/navigation/nav-settings-active.svg
        qml/assets/l1w/paw_l1w_mobile.pmesh
        qml/assets/status/status-battery.svg
        qml/assets/status/status-wifi.svg
        qml/assets/status/status-wifi-0.svg
        qml/assets/status/status-wifi-1.svg
        qml/assets/status/status-wifi-2.svg
        qml/assets/status/status-wifi-3.svg
        qml/assets/pilot/wifi-0-day.svg
        qml/assets/pilot/wifi-1-day.svg
        qml/assets/pilot/wifi-2-day.svg
        qml/assets/pilot/wifi-3-day.svg
        qml/assets/pilot/wifi-off-day.svg
        qml/assets/pilot/wifi-connected-day.svg
        qml/assets/pilot/wifi-0-night.svg
        qml/assets/pilot/wifi-1-night.svg
        qml/assets/pilot/wifi-2-night.svg
        qml/assets/pilot/wifi-3-night.svg
        qml/assets/pilot/wifi-off-night.svg
        qml/assets/pilot/wifi-connected-night.svg
    SOURCES
        handoverclient.cpp
        handoverclient.h
        maplibrary.cpp
        maplibrary.h
        mapviewport.cpp
        mapviewport.h
        mjpegstreamitem.cpp
        mjpegstreamitem.h
        rtspstreamitem.cpp
        rtspstreamitem.h
)

target_link_libraries(duojin_l1w_remote PRIVATE
    Qt6::Core
    Qt6::Concurrent
    Qt6::Gui
    Qt6::Multimedia
    Qt6::Network
    Qt6::OpenGL
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

target_compile_definitions(duojin_l1w_remote PRIVATE
    DUOJIN_L1W_REMOTE_VERSION="${PROJECT_VERSION}"
)

if(PILOT_UI_TESTS)
    find_package(Qt6 6.8 REQUIRED COMPONENTS QuickTest Test)
    # Keep test imports outside Android's recursive source QML deployment scan.
    foreach(test_qml IN ITEMS FakePlatform.qml FakeRemote.qml tst_pilot.qml)
        configure_file("tests/${test_qml}.in" "ui-tests/${test_qml}" COPYONLY)
    endforeach()
    # Exercise the older standalone pages too, without packaging them in the app.
    foreach(legacy_qml IN ITEMS MappingPage.qml NavigationPage.qml CompactButton.qml)
        configure_file("qml/${legacy_qml}" "ui-tests/${legacy_qml}" COPYONLY)
    endforeach()
    qt_add_executable(pilot_controller_tests tests/tst_controller.cpp remotecontroller.cpp remotecontroller.h platformbridge.cpp platformbridge.h maplibrary.cpp maplibrary.h)
    target_include_directories(pilot_controller_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pilot_controller_tests PRIVATE Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Test)
    qt_add_executable(pilot_handover_tests tests/tst_handoverclient.cpp handoverclient.cpp handoverclient.h)
    target_include_directories(pilot_handover_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(pilot_handover_tests PRIVATE Qt6::Core Qt6::Network Qt6::Qml Qt6::Test)
    target_link_libraries(duojin_l1w_remote PRIVATE Qt6::QuickTest)
    target_compile_definitions(duojin_l1w_remote PRIVATE
        PILOT_UI_TESTS=1
        QUICK_TEST_SOURCE_DIR="${CMAKE_CURRENT_BINARY_DIR}/ui-tests"
    )
endif()

if(ANDROID)
    set(DUOJIN_FFMPEG_ROOT "/opt/ffmpeg-android-arm64" CACHE PATH
        "Root of the static Android FFmpeg build")
    foreach(ffmpeg_library IN ITEMS avformat avcodec swscale avutil)
        add_library(duojin_ffmpeg_${ffmpeg_library} STATIC IMPORTED)
        set_target_properties(duojin_ffmpeg_${ffmpeg_library} PROPERTIES
            IMPORTED_LOCATION "${DUOJIN_FFMPEG_ROOT}/lib/lib${ffmpeg_library}.a"
        )
    endforeach()
    target_include_directories(duojin_l1w_remote PRIVATE
        "${DUOJIN_FFMPEG_ROOT}/include"
    )
    target_link_libraries(duojin_l1w_remote PRIVATE
        duojin_ffmpeg_avformat
        duojin_ffmpeg_avcodec
        duojin_ffmpeg_swscale
        duojin_ffmpeg_avutil
        android
        log
        m
        z
    )
    target_compile_definitions(duojin_l1w_remote PRIVATE DUOJIN_HAS_FFMPEG=1)

    set_target_properties(duojin_l1w_remote PROPERTIES
        QT_ANDROID_ABIS "arm64-v8a"
        QT_ANDROID_MIN_SDK_VERSION 30
        QT_ANDROID_PACKAGE_NAME "com.duojin.l1wremote"
        QT_ANDROID_PACKAGE_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/android"
        QT_ANDROID_TARGET_SDK_VERSION 34
        QT_ANDROID_VERSION_CODE 156
        QT_ANDROID_VERSION_NAME "${PROJECT_VERSION}"
    )
endif()

install(TARGETS duojin_l1w_remote
    BUNDLE DESTINATION .
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)
