cmake_minimum_required(VERSION 3.16)
project(duojin_l1w_safety LANGUAGES CXX)

find_package(ament_cmake REQUIRED)
find_package(ament_cmake_gtest REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(localization REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(robots_dog_msgs REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_srvs REQUIRED)

add_executable(safety_supervisor src/safety_supervisor.cpp)
target_compile_features(safety_supervisor PRIVATE cxx_std_17)
target_include_directories(safety_supervisor PRIVATE include)
ament_target_dependencies(
  safety_supervisor
  diagnostic_msgs
  geometry_msgs
  localization
  nav_msgs
  rclcpp
  robots_dog_msgs
  sensor_msgs
  std_srvs
)

install(TARGETS safety_supervisor DESTINATION lib/${PROJECT_NAME})
install(DIRECTORY config launch DESTINATION share/${PROJECT_NAME})

if(BUILD_TESTING)
  ament_add_gtest(safety_logic_test test/safety_logic_test.cpp)
  target_compile_features(safety_logic_test PRIVATE cxx_std_17)
  target_include_directories(safety_logic_test PRIVATE include)
endif()

ament_package()
