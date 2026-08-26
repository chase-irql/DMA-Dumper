#pragma once

#include "AppTypes.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class DMA;

namespace dma_dumper {

// Owns the StrataDMA instance and guarantees that every backend operation is
// executed on one joined worker thread.
class DmaWorker final {
public:
    explicit DmaWorker(std::string memoryMapPath = {});
    ~DmaWorker();

    DmaWorker(const DmaWorker&) = delete;
    DmaWorker& operator=(const DmaWorker&) = delete;
    DmaWorker(DmaWorker&&) = delete;
    DmaWorker& operator=(DmaWorker&&) = delete;

    // Start is idempotent. Construction does not touch the DMA runtime, which
    // lets the GUI finish creating before initialization begins.
    void Start();
    void Stop();

    std::uint64_t RequestProcessRefresh();
    std::uint64_t SelectProcess(std::uint32_t pid);
    std::uint64_t RequestModuleRefresh();
    std::uint64_t RequestDump(const ModuleInfo& module,
        std::string outputPath);

    bool TryPopEvent(WorkerEvent& event);
    std::vector<WorkerEvent> PollEvents();
    BackendStatus Status() const;
    bool IsBusy() const noexcept { return busy_.load(); }

private:
    enum class CommandKind {
        RefreshProcesses,
        SelectProcess,
        RefreshModules,
        DumpModule,
    };

    struct Command {
        CommandKind kind = CommandKind::RefreshProcesses;
        std::uint64_t generation = 0;
        std::uint64_t selectionGeneration = 0;
        std::uint32_t pid = 0;
        ModuleInfo module;
        std::string outputPath;
    };

    void ThreadMain();
    void InitializeBackend();
    void Execute(const Command& command);
    void RefreshProcesses(const Command& command);
    void SelectAndRefreshModules(const Command& command);
    void RefreshModules(const Command& command);
    void DumpModule(const Command& command);

    bool EnsureAttached(std::uint32_t pid, std::string& error);
    bool ReadModules(std::uint32_t pid, std::vector<ModuleInfo>& modules,
        std::string& error);
    bool IsCurrentSelection(const Command& command) const noexcept;

    std::uint64_t NextGeneration() noexcept;
    void Enqueue(Command command);
    void Publish(WorkerEvent event);
    void SetStatus(BackendStatus status);

    std::string memoryMapPath_;
    DMA* dma_ = nullptr;
    std::thread thread_;

    mutable std::mutex commandMutex_;
    std::condition_variable commandReady_;
    std::deque<Command> commands_;
    bool started_ = false;
    bool stopping_ = false;

    mutable std::mutex eventMutex_;
    std::deque<WorkerEvent> events_;

    mutable std::mutex statusMutex_;
    BackendStatus status_;

    std::atomic<bool> busy_{ false };
    std::atomic<std::uint64_t> generation_{ 0 };
    std::atomic<std::uint64_t> processGeneration_{ 0 };
    std::atomic<std::uint64_t> selectionGeneration_{ 0 };
    std::atomic<std::uint64_t> moduleGeneration_{ 0 };
    std::atomic<std::uint32_t> requestedPid_{ 0 };
    std::uint32_t attachedPid_ = 0;
};

} // namespace dma_dumper
