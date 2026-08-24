#include "program_supervisor.h"

#include <chrono>
#include <atomic>
#include <fstream>
#include <iostream>
#include <thread>
#include <unistd.h>

int main()
{
    const std::string path = "/tmp/l1w-program-supervisor-"
        + std::to_string(::getpid()) + ".json";
    {
        std::ofstream output(path);
        output << R"({"programs":[{"id":"wait","label":"Wait","description":"test","exclusive_sdk":true,"argv":["/bin/sleep","30"]}]})";
    }

    std::atomic<int> releases{0};
    std::atomic<int> acquisitions{0};
    {
        duojin::remote::ProgramSupervisor supervisor(
            path, [&](bool enabled) {
                enabled ? ++acquisitions : ++releases;
                return true;
            });
        std::string error;
        if (!supervisor.start("wait", error))
            return 1;
        if (supervisor.manualControlAvailable() || releases != 1)
            return 2;
        if (!supervisor.stop("wait", error))
            return 3;
        for (int attempt = 0; attempt < 50 && acquisitions == 0; ++attempt)
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        if (acquisitions != 1 || !supervisor.manualControlAvailable())
            return 4;
    }
    ::unlink(path.c_str());
    std::cout << "program supervisor lifecycle passed\n";
    return 0;
}
