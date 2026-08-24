#include "program_supervisor.h"

#include <nlohmann/json.hpp>

#include <chrono>
#include <cerrno>
#include <csignal>
#include <fstream>
#include <stdexcept>
#include <sys/wait.h>
#include <unistd.h>

namespace duojin::remote {

ProgramSupervisor::ProgramSupervisor(std::string catalogPath,
                                     SdkOwnership setSdkEnabled)
    : m_setSdkEnabled(std::move(setSdkEnabled))
{
    if (!catalogPath.empty())
        loadCatalog(catalogPath);
}

ProgramSupervisor::~ProgramSupervisor()
{
    stopRunningProgram();
    for (auto &thread : m_monitors) {
        if (thread.joinable())
            thread.join();
    }
}

void ProgramSupervisor::loadCatalog(const std::string &path)
{
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("cannot open program catalog: " + path);
    const auto document = nlohmann::json::parse(input);
    if (!document.is_object() || !document.contains("programs")
        || !document["programs"].is_array()) {
        throw std::runtime_error("program catalog must contain a programs array");
    }
    for (const auto &entry : document["programs"]) {
        Program program;
        program.snapshot.id = entry.value("id", "");
        program.snapshot.label = entry.value("label", "");
        program.snapshot.description = entry.value("description", "");
        program.snapshot.exclusiveSdk = entry.value("exclusive_sdk", false);
        if (program.snapshot.id.empty() || program.snapshot.label.empty()
            || !entry.contains("argv") || !entry["argv"].is_array()) {
            throw std::runtime_error("invalid program catalog entry");
        }
        for (const auto &argument : entry["argv"]) {
            if (!argument.is_string() || argument.get<std::string>().empty())
                throw std::runtime_error("program argv must contain non-empty strings");
            program.argv.push_back(argument.get<std::string>());
        }
        if (program.argv.empty())
            throw std::runtime_error("program argv cannot be empty");
        for (const auto &existing : m_programs) {
            if (existing.snapshot.id == program.snapshot.id)
                throw std::runtime_error("duplicate program id: " + program.snapshot.id);
        }
        m_programs.push_back(std::move(program));
    }
}

std::vector<ProgramSnapshot> ProgramSupervisor::snapshots() const
{
    std::lock_guard lock(m_mutex);
    std::vector<ProgramSnapshot> result;
    result.reserve(m_programs.size());
    for (const auto &program : m_programs)
        result.push_back(program.snapshot);
    return result;
}

bool ProgramSupervisor::manualControlAvailable() const
{
    std::lock_guard lock(m_mutex);
    for (const auto &program : m_programs) {
        if (program.pid > 0 && program.snapshot.exclusiveSdk)
            return false;
    }
    return true;
}

bool ProgramSupervisor::start(const std::string &id, std::string &error)
{
    std::size_t index = 0;
    bool exclusive = false;
    std::vector<std::string> argv;
    {
        std::lock_guard lock(m_mutex);
        for (; index < m_programs.size(); ++index) {
            if (m_programs[index].snapshot.id == id)
                break;
        }
        if (index == m_programs.size()) {
            error = "unknown_program";
            return false;
        }
        for (const auto &program : m_programs) {
            if (program.pid > 0) {
                error = program.snapshot.id == id ? "program_already_running"
                                                   : "another_program_running";
                return false;
            }
        }
        exclusive = m_programs[index].snapshot.exclusiveSdk;
        argv = m_programs[index].argv;
        m_programs[index].snapshot.state = "starting";
        m_programs[index].snapshot.error.clear();
    }

    if (exclusive && !m_setSdkEnabled(false)) {
        std::lock_guard lock(m_mutex);
        m_programs[index].snapshot.state = "failed";
        m_programs[index].snapshot.error = "sdk_release_failed";
        error = "sdk_release_failed";
        return false;
    }

    const pid_t pid = ::fork();
    if (pid == 0) {
        ::setpgid(0, 0);
        std::vector<char *> arguments;
        arguments.reserve(argv.size() + 1);
        for (auto &argument : argv)
            arguments.push_back(argument.data());
        arguments.push_back(nullptr);
        ::execvp(arguments[0], arguments.data());
        ::_exit(127);
    }
    if (pid < 0) {
        if (exclusive)
            m_setSdkEnabled(true);
        std::lock_guard lock(m_mutex);
        m_programs[index].snapshot.state = "failed";
        m_programs[index].snapshot.error = "process_start_failed";
        error = "process_start_failed";
        return false;
    }

    {
        std::lock_guard lock(m_mutex);
        m_programs[index].pid = pid;
        m_programs[index].snapshot.state = "running";
        m_programs[index].snapshot.exitCode = 0;
        m_monitors.emplace_back(&ProgramSupervisor::monitor, this, index, pid);
    }
    return true;
}

bool ProgramSupervisor::stop(const std::string &id, std::string &error)
{
    pid_t pid = -1;
    {
        std::lock_guard lock(m_mutex);
        for (auto &program : m_programs) {
            if (program.snapshot.id != id)
                continue;
            if (program.pid <= 0) {
                error = "program_not_running";
                return false;
            }
            pid = program.pid;
            program.snapshot.state = "stopping";
            break;
        }
    }
    if (pid <= 0) {
        error = "unknown_program";
        return false;
    }
    if (::kill(-pid, SIGTERM) != 0 && ::kill(pid, SIGTERM) != 0) {
        error = "program_stop_failed";
        return false;
    }
    return true;
}

void ProgramSupervisor::monitor(std::size_t index, pid_t pid)
{
    int status = 0;
    while (::waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    bool exclusive = false;
    {
        std::lock_guard lock(m_mutex);
        if (index >= m_programs.size() || m_programs[index].pid != pid)
            return;
        auto &program = m_programs[index];
        exclusive = program.snapshot.exclusiveSdk;
        program.pid = -1;
        if (WIFEXITED(status)) {
            program.snapshot.exitCode = WEXITSTATUS(status);
            program.snapshot.state = program.snapshot.exitCode == 0 ? "stopped" : "failed";
            if (program.snapshot.exitCode != 0)
                program.snapshot.error = "process_exit_" + std::to_string(program.snapshot.exitCode);
        } else {
            program.snapshot.exitCode = 128 + (WIFSIGNALED(status) ? WTERMSIG(status) : 0);
            program.snapshot.state = "stopped";
        }
    }
    if (exclusive && !m_setSdkEnabled(true)) {
        std::lock_guard lock(m_mutex);
        m_programs[index].snapshot.state = "failed";
        m_programs[index].snapshot.error = "sdk_reacquire_failed";
    }
}

void ProgramSupervisor::stopRunningProgram()
{
    pid_t pid = -1;
    {
        std::lock_guard lock(m_mutex);
        for (auto &program : m_programs) {
            if (program.pid > 0) {
                pid = program.pid;
                program.snapshot.state = "stopping";
                break;
            }
        }
    }
    if (pid <= 0)
        return;
    ::kill(-pid, SIGTERM);
    for (int attempt = 0; attempt < 20; ++attempt) {
        {
            std::lock_guard lock(m_mutex);
            bool running = false;
            for (const auto &program : m_programs)
                running = running || program.pid == pid;
            if (!running)
                return;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    ::kill(-pid, SIGKILL);
}

} // namespace duojin::remote
