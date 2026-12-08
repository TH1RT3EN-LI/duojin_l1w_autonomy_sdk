cmake_minimum_required(VERSION 3.21)

project(duojin_l1w_remote_gateway VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(nlohmann_json 3.10 REQUIRED)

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
    "${GENISOM_SDK_ROOT}/lib/zsl-1w/${L1W_SDK_ARCH}/${L1W_SDK_LIBRARY}"
)

if(NOT EXISTS "${L1W_SDK_LIBRARY_PATH}")
    message(FATAL_ERROR "L1W SDK library not found: ${L1W_SDK_LIBRARY_PATH}")
endif()

add_library(genisom_l1w_sdk SHARED IMPORTED GLOBAL)
set_target_properties(genisom_l1w_sdk PROPERTIES
    IMPORTED_LOCATION "${L1W_SDK_LIBRARY_PATH}"
)

add_library(duojin_l1w_gateway_core STATIC
    command_arbiter.cpp
    command_arbiter.h
)

target_include_directories(duojin_l1w_gateway_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}"
)

target_link_libraries(duojin_l1w_gateway_core PUBLIC
    Threads::Threads
)

add_executable(duojin_l1w_remote_gateway
    arm_battery_forwarder.cpp
    arm_battery_forwarder.h
    battery_box_reader.cpp
    battery_box_reader.h
    control_server.cpp
    control_server.h
    gateway_config.cpp
    gateway_config.h
    main.cpp
    program_supervisor.cpp
    program_supervisor.h
    robot_runtime.cpp
    robot_runtime.h
    workflow_bridge.cpp
    workflow_bridge.h
)

target_include_directories(duojin_l1w_remote_gateway PRIVATE
    "${GENISOM_SDK_ROOT}/include"
)

target_link_libraries(duojin_l1w_remote_gateway PRIVATE
    duojin_l1w_gateway_core
    genisom_l1w_sdk
    nlohmann_json::nlohmann_json
    Threads::Threads
)

set_target_properties(duojin_l1w_remote_gateway PROPERTIES
    BUILD_RPATH "$ORIGIN"
    INSTALL_RPATH "$ORIGIN"
)

add_custom_command(TARGET duojin_l1w_remote_gateway POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${L1W_SDK_LIBRARY_PATH}"
        "$<TARGET_FILE_DIR:duojin_l1w_remote_gateway>/${L1W_SDK_LIBRARY}"
    COMMENT "Copying the bundled L1W SDK beside the gateway"
)

include(CTest)
if(BUILD_TESTING)
    # Offline protocol evidence only: it is deliberately not linked to the
    # gateway until real control-ownership handoff has been verified.
    add_executable(official_lock_protocol_test
        official_lock_protocol.cpp tests/official_lock_protocol_test.cpp)
    target_include_directories(official_lock_protocol_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(official_lock_protocol_test PRIVATE nlohmann_json::nlohmann_json)
    add_test(NAME official_lock_protocol_test COMMAND official_lock_protocol_test)
    option(DUOJIN_GATEWAY_SOCKET_TESTS
        "Build Python-driven loopback socket integration tests" OFF)
    if(DUOJIN_GATEWAY_SOCKET_TESTS)
        find_package(Python3 REQUIRED COMPONENTS Interpreter)
        # This entry point does not start RobotRuntime and uses loopback.
        add_executable(control_server_test_gateway
            tests/control_server_test_main.cpp control_server.cpp battery_box_reader.cpp arm_battery_forwarder.cpp program_supervisor.cpp
            robot_runtime.cpp workflow_bridge.cpp tests/fake_robot_sdk.cpp
        )
        target_include_directories(control_server_test_gateway PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}" "${GENISOM_SDK_ROOT}/include")
        target_link_libraries(control_server_test_gateway PRIVATE
            duojin_l1w_gateway_core nlohmann_json::nlohmann_json Threads::Threads)
        add_test(NAME control_server_integration_test
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tests/control_server_integration_test.py
                    $<TARGET_FILE:control_server_test_gateway>)
        set_tests_properties(control_server_integration_test PROPERTIES TIMEOUT 30)
    else()
        message(STATUS "Python socket integration test disabled; set DUOJIN_GATEWAY_SOCKET_TESTS=ON to include it")
    endif()

    add_executable(arm_battery_forwarder_test tests/arm_battery_forwarder_test.cpp arm_battery_forwarder.cpp)
    target_include_directories(arm_battery_forwarder_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(arm_battery_forwarder_test PRIVATE nlohmann_json::nlohmann_json Threads::Threads)
    add_test(NAME arm_battery_forwarder_test COMMAND arm_battery_forwarder_test)

    add_executable(battery_box_reader_test tests/battery_box_reader_test.cpp battery_box_reader.cpp)
    target_include_directories(battery_box_reader_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(battery_box_reader_test PRIVATE nlohmann_json::nlohmann_json Threads::Threads)
    add_test(NAME battery_box_reader_test COMMAND battery_box_reader_test)

    add_executable(command_arbiter_test
        tests/command_arbiter_test.cpp
    )
    target_link_libraries(command_arbiter_test PRIVATE
        duojin_l1w_gateway_core
    )
    add_test(NAME command_arbiter_test COMMAND command_arbiter_test)

    # The SDK implementation is replaced with an in-process fake; this test
    # cannot issue commands to a physical robot.
    add_executable(robot_runtime_test
        robot_runtime.cpp
        tests/fake_robot_sdk.cpp
        tests/robot_runtime_test.cpp
    )
    target_include_directories(robot_runtime_test PRIVATE
        "${GENISOM_SDK_ROOT}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests"
    )
    target_link_libraries(robot_runtime_test PRIVATE duojin_l1w_gateway_core Threads::Threads)
    add_test(NAME robot_runtime_test COMMAND robot_runtime_test)

    add_executable(program_supervisor_test
        program_supervisor.cpp
        program_supervisor.h
        tests/program_supervisor_test.cpp
    )
    target_include_directories(program_supervisor_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(program_supervisor_test PRIVATE
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    add_test(NAME program_supervisor_test COMMAND program_supervisor_test)

    add_executable(workflow_bridge_test
        workflow_bridge.cpp
        workflow_bridge.h
        tests/workflow_bridge_test.cpp
    )
    target_include_directories(workflow_bridge_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(workflow_bridge_test PRIVATE
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    add_test(NAME workflow_bridge_test COMMAND workflow_bridge_test)

    add_executable(workflow_queue_test workflow_bridge.cpp tests/workflow_queue_test.cpp)
    target_include_directories(workflow_queue_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(workflow_queue_test PRIVATE nlohmann_json::nlohmann_json Threads::Threads)
    add_test(NAME workflow_queue_test COMMAND workflow_queue_test)

    add_executable(valve_relay_test
        gateway_config.h
        valve_relay.cpp
        valve_relay.h
        tests/valve_relay_test.cpp
    )
    target_include_directories(valve_relay_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(valve_relay_test PRIVATE
        nlohmann_json::nlohmann_json
        Threads::Threads
    )
    add_test(NAME valve_relay_test COMMAND valve_relay_test)
endif()

install(TARGETS duojin_l1w_remote_gateway
    RUNTIME DESTINATION bin
)
