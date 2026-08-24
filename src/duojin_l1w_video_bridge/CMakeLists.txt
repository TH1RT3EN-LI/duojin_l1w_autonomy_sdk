cmake_minimum_required(VERSION 3.8)
project(duojin_l1w_video_bridge)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(JPEG REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(realsense2 QUIET)

add_executable(l1w_depth_mjpeg_server src/depth_mjpeg_server.cpp)
add_executable(l1w_thermal_mjpeg_server src/thermal_mjpeg_server.cpp)
ament_target_dependencies(l1w_depth_mjpeg_server rclcpp sensor_msgs)
target_link_libraries(l1w_depth_mjpeg_server JPEG::JPEG)
target_link_libraries(l1w_thermal_mjpeg_server JPEG::JPEG)
if(realsense2_FOUND)
    target_link_libraries(l1w_depth_mjpeg_server realsense2::realsense2)
    target_compile_definitions(l1w_depth_mjpeg_server PRIVATE DUOJIN_HAS_REALSENSE2=1)
endif()

install(TARGETS
    l1w_depth_mjpeg_server
    l1w_thermal_mjpeg_server
    DESTINATION lib/${PROJECT_NAME}
)
install(PROGRAMS scripts/l1w_camera_mjpeg_gateway.py DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY launch DESTINATION share/${PROJECT_NAME})

ament_package()
