cmake_minimum_required(VERSION 3.16)
project(duojin_l1w_loop_closure LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(ament_cmake REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(Eigen3 REQUIRED NO_MODULE)
find_package(fast_gicp REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(message_filters REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(PCL REQUIRED COMPONENTS common filters io)
find_package(pcl_conversions REQUIRED)
find_package(rclcpp REQUIRED)
find_package(robot_slam REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_srvs REQUIRED)

add_library(
  pose_graph_2d
  src/pose_graph_2d.cpp
  src/keyframe_policy.cpp
)
target_include_directories(
  pose_graph_2d
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(pose_graph_2d PUBLIC Eigen3::Eigen)

add_executable(loop_closure_node src/loop_closure_node.cpp)
target_include_directories(
  loop_closure_node
  PRIVATE
    ${PCL_INCLUDE_DIRS}
)
target_link_libraries(
  loop_closure_node
  pose_graph_2d
  ${PCL_LIBRARIES}
)
ament_target_dependencies(
  loop_closure_node
  diagnostic_msgs
  fast_gicp
  geometry_msgs
  message_filters
  nav_msgs
  pcl_conversions
  rclcpp
  robot_slam
  sensor_msgs
  std_srvs
)

install(
  TARGETS pose_graph_2d loop_closure_node
  EXPORT pose_graph_2d_targets
  ARCHIVE DESTINATION lib
  LIBRARY DESTINATION lib
  RUNTIME DESTINATION lib/${PROJECT_NAME}
)
install(DIRECTORY include/ DESTINATION include)
install(
  DIRECTORY config launch
  DESTINATION share/${PROJECT_NAME}
)
install(
  FILES README.md
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(pose_graph_2d_test test/pose_graph_2d_test.cpp)
  target_link_libraries(pose_graph_2d_test pose_graph_2d)
  ament_add_gtest(keyframe_policy_test test/keyframe_policy_test.cpp)
  target_link_libraries(keyframe_policy_test pose_graph_2d)
endif()

ament_export_targets(pose_graph_2d_targets HAS_LIBRARY_TARGET)
ament_export_dependencies(Eigen3)
ament_package()
