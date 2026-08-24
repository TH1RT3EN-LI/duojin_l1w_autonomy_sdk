cmake_minimum_required(VERSION 3.8)
project(duojin_l1w_sensor_adapter)

find_package(ament_cmake REQUIRED)

install(
  DIRECTORY config launch
  DESTINATION share/${PROJECT_NAME}
)

if(BUILD_TESTING)
  find_package(ament_cmake_pytest REQUIRED)
  ament_add_pytest_test(
    sensor_adapter_config_test
    test/test_sensor_adapter_config.py
  )
endif()

ament_package()
