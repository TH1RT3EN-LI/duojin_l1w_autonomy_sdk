cmake_minimum_required(VERSION 3.8)
project(duojin_l1w_localization)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(localization REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(robots_dog_msgs REQUIRED)
find_package(tf2 REQUIRED)
find_package(tf2_geometry_msgs REQUIRED)
find_package(tf2_ros REQUIRED)

add_executable(map_odom_corrector
  src/map_odom_corrector.cpp
)
target_include_directories(map_odom_corrector PRIVATE include)
ament_target_dependencies(map_odom_corrector
  diagnostic_msgs
  localization
  nav_msgs
  rclcpp
  robots_dog_msgs
  tf2
  tf2_geometry_msgs
  tf2_ros
)

install(
  TARGETS map_odom_corrector
  DESTINATION lib/${PROJECT_NAME}
)
install(
  DIRECTORY config launch
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(transform_math_test test/transform_math_test.cpp)
  if(TARGET transform_math_test)
    target_include_directories(transform_math_test PRIVATE include)
    ament_target_dependencies(transform_math_test tf2)
  endif()
endif()

ament_package()
