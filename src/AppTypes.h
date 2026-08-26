#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace dma_dumper {

enum class BackendState {
    Starting,
    Ready,
    RuntimeUnavailable,
    Error,
    Stopped,
};

struct BackendStatus {
    BackendState state = BackendState::Starting;
    std::string message;

    bool IsReady() const noexcept { return state == BackendState::Ready; }
};

struct ProcessInfo {
    std::uint32_t pid = 0;
    std::uint32_t sessionId = 0;
    bool wow64 = false;
    std::string name;
    std::string path;
};

struct ModuleInfo {
    std::uint64_t baseAddress = 0;
    std::uint64_t entryPoint = 0;
    std::uint64_t imageSize = 0;
    std::uint64_t rawFileSize = 0;
    bool wow64 = false;
    std::string name;
    std::string path;
};

enum class WorkerEventKind {
    BackendStatusChanged,
    ProcessesUpdated,
    ProcessSelected,
    ModulesUpdated,
    DumpStarted,
    DumpSucceeded,
    DumpFailed,
    Error,
};

struct WorkerEvent {
    WorkerEventKind kind = WorkerEventKind::BackendStatusChanged;
    std::uint64_t generation = 0;
    BackendStatus backend;
    std::uint32_t pid = 0;
    std::uint64_t moduleBase = 0;
    std::string moduleName;
    std::string outputPath;
    std::string message;
    std::vector<ProcessInfo> processes;
    std::vector<ModuleInfo> modules;
};

// VMMDLL may retain terminated entries in its process map. The UI only shows
// live, addressable processes.
bool IsLiveProcess(std::uint32_t pid, std::uint32_t state) noexcept;

std::string FileNameFromPath(const std::string& path);
std::string PreferredProcessName(const std::string& name,
    const std::string& longName);
std::string SanitizeFileName(const std::string& name);
std::string DefaultDumpFileName(const ModuleInfo& module);
bool SameModuleIdentity(const ModuleInfo& lhs, const ModuleInfo& rhs) noexcept;

void SortProcesses(std::vector<ProcessInfo>& processes);
void SortModules(std::vector<ModuleInfo>& modules);

} // namespace dma_dumper
