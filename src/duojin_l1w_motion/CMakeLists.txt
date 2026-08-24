cmake_minimum_required(VERSION 3.8)
project(duojin_l1w_motion)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(ament_cmake REQUIRED)
find_package(diagnostic_msgs REQUIRED)
find_package(geometry_msgs REQUIRED)
find_package(nav_msgs REQUIRED)
find_package(rclcpp REQUIRED)
find_package(sensor_msgs REQUIRED)
find_package(std_srvs REQUIRED)
find_package(tf2_ros REQUIRED)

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

add_library(genisom_l1w_motion_sdk SHARED IMPORTED GLOBAL)
set_target_properties(genisom_l1w_motion_sdk PROPERTIES
  IMPORTED_LOCATION "${L1W_SDK_LIBRARY_PATH}"
)

add_executable(l1w_robot_agent src/l1w_robot_agent.cpp)
target_include_directories(l1w_robot_agent PRIVATE
  include
  "${GENISOM_SDK_ROOT}/include"
)
ament_target_dependencies(l1w_robot_agent
  diagnostic_msgs
  geometry_msgs
  nav_msgs
  rclcpp
  sensor_msgs
  std_srvs
  tf2_ros
)
target_link_libraries(l1w_robot_agent genisom_l1w_motion_sdk)
set_target_properties(l1w_robot_agent PROPERTIES
  BUILD_RPATH "${GENISOM_SDK_ROOT}/lib/zsl-1w/${L1W_SDK_ARCH}"
  INSTALL_RPATH "$ORIGIN"
)

install(
  TARGETS l1w_robot_agent
  DESTINATION lib/${PROJECT_NAME}
)
install(
  FILES "${L1W_SDK_LIBRARY_PATH}"
  DESTINATION lib/${PROJECT_NAME}
)
install(
  DIRECTORY config launch
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_gtest REQUIRED)
  ament_add_gtest(state_validation_test test/state_validation_test.cpp)
  if(TARGET state_validation_test)
    target_include_directories(state_validation_test PRIVATE include)
  endif()
endif()

ament_package()
