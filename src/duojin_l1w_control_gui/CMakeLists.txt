cmake_minimum_required(VERSION 3.21)

project(duojin_l1w_control_gui VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS
    Core
    Gui
    Network
    Quick
    QuickControls2
    Quick3D
    Multimedia
)
find_package(PkgConfig REQUIRED)
find_package(Threads REQUIRED)
find_package(ament_cmake REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(robots_dog_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
pkg_check_modules(GSTREAMER REQUIRED IMPORTED_TARGET
    gstreamer-1.0>=1.16
    gstreamer-app-1.0
    gstreamer-video-1.0
)

qt_add_executable(duojin_l1w_console
    app/main.cpp
    app/robotcontroller.cpp
    app/robotcontroller.h
    app/rtspvideoplayer.cpp
    app/rtspvideoplayer.h
    app/scenegeometry.cpp
    app/scenegeometry.h
    app/slamcontroller.cpp
    app/slamcontroller.h
    app/qml/qml.qrc
)

set(REPOSITORY_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(GENISOM_SDK_ROOT "${REPOSITORY_ROOT}/vendor/genisom_l1_sdk_old")

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" L1W_SYSTEM_PROCESSOR)
if(L1W_SYSTEM_PROCESSOR MATCHES "^(x86_64|amd64)$")
    set(L1W_SDK_ARCH "x86_64")
    set(L1W_SDK_LIBRARY "libmc_sdk_zsl_1w_x86_64.so")
elseif(L1W_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$")
    set(L1W_SDK_ARCH "aarch64")
    set(L1W_SDK_LIBRARY "libmc_sdk_zsl_1w_aarch64.so")
else()
    message(FATAL_ERROR "The bundled L1W SDK does not support ${CMAKE_SYSTEM_PROCESSOR}")
endif()

set(L1W_SDK_LIBRARY_PATH
    "${GENISOM_SDK_ROOT}/lib/zsl-1w/${L1W_SDK_ARCH}/${L1W_SDK_LIBRARY}")

if(NOT EXISTS "${L1W_SDK_LIBRARY_PATH}")
    message(FATAL_ERROR "L1W SDK library not found: ${L1W_SDK_LIBRARY_PATH}")
endif()

add_library(genisom_l1w_sdk SHARED IMPORTED GLOBAL)
set_target_properties(genisom_l1w_sdk PROPERTIES
    IMPORTED_LOCATION "${L1W_SDK_LIBRARY_PATH}"
)

target_include_directories(duojin_l1w_console PRIVATE
    "${GENISOM_SDK_ROOT}/include"
)

target_link_libraries(duojin_l1w_console PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Quick3D
    Qt6::Multimedia
    PkgConfig::GSTREAMER
    Threads::Threads
    genisom_l1w_sdk
    rclcpp::rclcpp
    nav_msgs::nav_msgs__rosidl_typesupport_cpp
    robots_dog_msgs::robots_dog_msgs__rosidl_typesupport_cpp
    sensor_msgs::sensor_msgs__rosidl_typesupport_cpp
)

set_target_properties(duojin_l1w_console PROPERTIES
    WIN32_EXECUTABLE TRUE
    MACOSX_BUNDLE TRUE
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)

add_custom_command(TARGET duojin_l1w_console POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${L1W_SDK_LIBRARY_PATH}"
        "$<TARGET_FILE_DIR:duojin_l1w_console>/${L1W_SDK_LIBRARY}"
    COMMENT "Copying the bundled L1W SDK beside the application"
)

install(TARGETS duojin_l1w_console
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin
)
