#include "command_arbiter.h"
#include "control_server.h"
#include "gateway_config.h"
#include "robot_runtime.h"
#include "program_supervisor.h"
#include "workflow_bridge.h"

#include <csignal>
#include <cstdlib>
#include <exception>
#include <iostream>

namespace {

duojin::remote::ControlServer *activeServer = nullptr;

void handleSignal(int)
{
    if (activeServer)
        activeServer->stop();
}

} // namespace

int main(int argc, char **argv)
{
    try {
        const auto config = duojin::remote::parseGatewayConfig(argc, argv);
        const char *stopStateFile = std::getenv("DUOJIN_STOP_STATE_FILE");
        duojin::remote::CommandArbiter arbiter(stopStateFile ? stopStateFile : "");
        duojin::remote::RobotRuntime runtime(arbiter, config);
        duojin::remote::ProgramSupervisor programs(
            config.programCatalog,
            [&runtime](bool enabled) { return runtime.setSdkEnabled(enabled); });
        duojin::remote::WorkflowBridge workflow(
            config.workflowBridgeAddress, config.workflowBridgePort);
        duojin::remote::ControlServer server(
            arbiter, runtime, programs, workflow, config);
        activeServer = &server;
        std::signal(SIGINT, handleSignal);
        std::signal(SIGTERM, handleSignal);
        runtime.start();
        workflow.start();
        const int result = server.run();
        workflow.stop();
        runtime.stop();
        activeServer = nullptr;
        return result;
    } catch (const std::exception &exception) {
        if (std::string(exception.what()) != "help")
            std::cerr << "error: " << exception.what() << '\n';
        std::cerr << duojin::remote::gatewayUsage(argv[0]) << '\n';
        return std::string(exception.what()) == "help" ? 0 : 2;
    }
}
