cmake_minimum_required(VERSION 3.21)

project(duojin_l1w_android_remote VERSION 0.5.74 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS
    Core
    Concurrent
    Gui
    Multimedia
    Network
    Qml
    Quick
    QuickControls2
)

qt_standard_project_setup(REQUIRES 6.8)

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

set_source_files_properties(qml/RemoteTheme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(duojin_l1w_remote
    URI DuoJin.L1W.Remote
    VERSION 1.0
    QML_FILES
        qml/ActionDrawer.qml
        qml/HoldActionButton.qml
        qml/CompactButton.qml
        qml/CameraModeButton.qml
        qml/CameraSelector.qml
        qml/ConnectionSetupPage.qml
        qml/ControlScopeAlarm.qml
        qml/LeftNavigationDrawer.qml
        qml/Main.qml
        qml/MappingLockAlarm.qml
        qml/MappingPage.qml
        qml/NavigationEdgeHandle.qml
        qml/NavigationPage.qml
        qml/RemoteControlPage.qml
        qml/SpeedDashboard.qml
        qml/RemoteTheme.qml
        qml/SettingsPage.qml
        qml/TopStatusBar.qml
        qml/ValveSwitch.qml
        qml/VideoPanel.qml
    RESOURCES
        qml/assets/action-poses/l1w-action-poses.png
        qml/assets/actions/action-motion.svg
        qml/assets/branding/app-logo.png
        qml/assets/branding/pawpilot-wordmark.svg
        qml/assets/dog-controller-actions/crawl.png
        qml/assets/dog-controller-actions/lock.png
        qml/assets/dog-controller-actions/stand.png
        qml/assets/dog-controller-actions/stay.png
        qml/assets/camera/camera-depth.svg
        qml/assets/camera/camera-ir1.svg
        qml/assets/camera/camera-ir2.svg
        qml/assets/camera/camera-rgb.svg
        qml/assets/camera/camera-thermal.svg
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
    SOURCES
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
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

target_compile_definitions(duojin_l1w_remote PRIVATE
    DUOJIN_L1W_REMOTE_VERSION="${PROJECT_VERSION}"
)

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
        QT_ANDROID_VERSION_CODE 89
        QT_ANDROID_VERSION_NAME "0.5.74"
    )
endif()

install(TARGETS duojin_l1w_remote
    BUNDLE DESTINATION .
    LIBRARY DESTINATION lib
    RUNTIME DESTINATION bin
)
