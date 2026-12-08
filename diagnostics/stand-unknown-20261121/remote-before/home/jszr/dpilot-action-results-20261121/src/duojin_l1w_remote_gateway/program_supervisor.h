#pragma once

#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <sys/types.h>

namespace duojin::remote {

struct ProgramSnapshot {
    std::string id;
    std::string label;
    std::string description;
    std::string state = "stopped";
    bool exclusiveSdk = false;
    int exitCode = 0;
    std::string error;
};

class ProgramSupervisor final
{
public:
    using SdkOwnership = std::function<bool(bool)>;

    ProgramSupervisor(std::string catalogPath, SdkOwnership setSdkEnabled);
    ~ProgramSupervisor();

    ProgramSupervisor(const ProgramSupervisor &) = delete;
    ProgramSupervisor &operator=(const ProgramSupervisor &) = delete;

    std::vector<ProgramSnapshot> snapshots() const;
    bool manualControlAvailable() const;
    bool start(const std::string &id, std::string &error);
    bool stop(const std::string &id, std::string &error);

private:
    struct Program {
        ProgramSnapshot snapshot;
        std::vector<std::string> argv;
        pid_t pid = -1;
    };

    void loadCatalog(const std::string &path);
    void monitor(std::size_t index, pid_t pid);
    void stopRunningProgram();

    SdkOwnership m_setSdkEnabled;
    mutable std::mutex m_mutex;
    std::vector<Program> m_programs;
    std::vector<std::thread> m_monitors;
};

} // namespace duojin::remote
