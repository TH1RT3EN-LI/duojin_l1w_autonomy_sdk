#include "command_arbiter.h"
#include "control_server.h"
#include "gateway_config.h"
#include "program_supervisor.h"
#include "robot_runtime.h"
#include "workflow_bridge.h"

#include <cstdlib>
#include <atomic>
#include <chrono>
#include <thread>
#include <unistd.h>

// This harness binds/connects only to loopback and links the fake SDK.
int main(int argc, char **argv)
{
    if (argc != 3)
        return 1;
    duojin::remote::GatewayConfig config;
    config.listenAddress = "127.0.0.1";
    config.listenPort = static_cast<std::uint16_t>(std::atoi(argv[1]));
    config.workflowBridgeAddress = "127.0.0.1";
    config.workflowBridgePort = static_cast<std::uint16_t>(std::atoi(argv[2]));
    config.token = "integration-test-token-only";
    if (const char *device = std::getenv("BATTERY_TEST_DEVICE"))
        config.batterySerialDevice = device;
    duojin::remote::CommandArbiter arbiter;
    duojin::remote::RobotRuntime runtime(arbiter, config);
    duojin::remote::ProgramSupervisor programs("", [](bool) { return false; });
    duojin::remote::WorkflowBridge workflow(config.workflowBridgeAddress, config.workflowBridgePort);
    duojin::remote::ControlServer server(arbiter, runtime, programs, workflow, config);
    const bool useRuntime = std::getenv("ACTION_RESULT_TEST") != nullptr;
    if (useRuntime) runtime.start();
    std::atomic<bool> watching{true};
    std::thread observer([&] {
        bool previous = arbiter.estopped();
        while (watching.load()) {
            const bool current = arbiter.estopped();
            if (current != previous) {
                const char event = current ? '1' : '0';
                (void)::write(STDERR_FILENO, &event, 1);
                previous = current;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    });
    workflow.start();
    const int result = server.run();
    workflow.stop();
    if (useRuntime) runtime.stop();
    watching.store(false);
    observer.join();
    return result;
}
