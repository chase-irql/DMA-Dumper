#include "DmaWorker.h"

#include <Windows.h>
#include <winternl.h>

#include <StrataDMA/DMA.hpp>

#include <algorithm>
#include <cctype>
#include <exception>
#include <memory>
#include <utility>

namespace dma_dumper {
namespace {

std::string ErrorMessage(const DMAOperationResult& result,
    const char* fallback)
{
    return result.message.empty() ? std::string(fallback) : result.message;
}

bool LooksLikeMissingRuntime(const std::string& message)
{
    std::string lowered;
    lowered.reserve(message.size());
    for (const char value : message) {
        lowered.push_back(static_cast<char>(
            std::tolower(static_cast<unsigned char>(value))));
    }

    constexpr const char* indicators[] = {
        "vmm.dll",
        "leechcore.dll",
        "vmm.so",
        "leechcore.so",
        "loadlibrary",
        "shared library",
        "shared object",
        "runtime dependency",
    };
    for (const char* indicator : indicators) {
        if (lowered.find(indicator) != std::string::npos) {
            return true;
        }
    }
    return false;
}

bool RuntimeDependenciesAvailable(std::string& error)
{
    HMODULE leechCore = LoadLibraryW(L"leechcore.dll");
    if (leechCore == nullptr) {
        error = "leechcore.dll is unavailable (Windows error " +
            std::to_string(GetLastError()) + ")";
        return false;
    }

    HMODULE vmm = LoadLibraryW(L"vmm.dll");
    if (vmm == nullptr) {
        const DWORD loadError = GetLastError();
        FreeLibrary(leechCore);
        error = "vmm.dll is unavailable (Windows error " +
            std::to_string(loadError) + ")";
        return false;
    }

    FreeLibrary(vmm);
    FreeLibrary(leechCore);
    return true;
}

ProcessInfo ConvertProcess(const DMAProcessInfo& source)
{
    ProcessInfo process;
    process.pid = static_cast<std::uint32_t>(source.pid);
    process.sessionId = static_cast<std::uint32_t>(source.sessionId);
    process.wow64 = source.wow64;
    process.name = PreferredProcessName(source.name, source.longName);
    process.path = source.longName;
    return process;
}

ModuleInfo ConvertModule(const DMAModuleInfo& source)
{
    ModuleInfo module;
    module.baseAddress = source.baseAddress;
    module.entryPoint = source.entryPoint;
    module.imageSize = source.imageSize;
    module.rawFileSize = source.rawFileSize;
    module.wow64 = source.wow64;
    module.name = source.name.empty()
        ? FileNameFromPath(source.fullName) : source.name;
    module.path = source.fullName;
    return module;
}

} // namespace

DmaWorker::DmaWorker(std::string memoryMapPath)
    : memoryMapPath_(std::move(memoryMapPath))
{
    status_.state = BackendState::Starting;
    status_.message = "Waiting to initialize StrataDMA";
}

DmaWorker::~DmaWorker()
{
    Stop();
}

void DmaWorker::Start()
{
    std::lock_guard<std::mutex> lock(commandMutex_);
    if (started_) {
        return;
    }

    stopping_ = false;
    started_ = true;
    thread_ = std::thread(&DmaWorker::ThreadMain, this);
}

void DmaWorker::Stop()
{
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        if (!started_) {
            return;
        }
        stopping_ = true;
        commands_.clear();
    }
    commandReady_.notify_one();

    if (thread_.joinable()) {
        thread_.join();
    }

    std::lock_guard<std::mutex> lock(commandMutex_);
    started_ = false;
}

std::uint64_t DmaWorker::RequestProcessRefresh()
{
    const auto generation = NextGeneration();
    processGeneration_.store(generation);

    Command command;
    command.kind = CommandKind::RefreshProcesses;
    command.generation = generation;
    Enqueue(std::move(command));
    return generation;
}

std::uint64_t DmaWorker::SelectProcess(std::uint32_t pid)
{
    const auto generation = NextGeneration();
    requestedPid_.store(pid);
    selectionGeneration_.store(generation);
    moduleGeneration_.store(generation);

    Command command;
    command.kind = CommandKind::SelectProcess;
    command.generation = generation;
    command.selectionGeneration = generation;
    command.pid = pid;
    Enqueue(std::move(command));
    return generation;
}

std::uint64_t DmaWorker::RequestModuleRefresh()
{
    const auto generation = NextGeneration();
    moduleGeneration_.store(generation);

    Command command;
    command.kind = CommandKind::RefreshModules;
    command.generation = generation;
    command.selectionGeneration = selectionGeneration_.load();
    command.pid = requestedPid_.load();
    Enqueue(std::move(command));
    return generation;
}

std::uint64_t DmaWorker::RequestDump(const ModuleInfo& module,
    std::string outputPath)
{
    const auto generation = NextGeneration();

    Command command;
    command.kind = CommandKind::DumpModule;
    command.generation = generation;
    command.selectionGeneration = selectionGeneration_.load();
    command.pid = requestedPid_.load();
    command.module = module;
    command.outputPath = std::move(outputPath);
    Enqueue(std::move(command));
    return generation;
}

bool DmaWorker::TryPopEvent(WorkerEvent& event)
{
    std::lock_guard<std::mutex> lock(eventMutex_);
    if (events_.empty()) {
        return false;
    }
    event = std::move(events_.front());
    events_.pop_front();
    return true;
}

std::vector<WorkerEvent> DmaWorker::PollEvents()
{
    std::vector<WorkerEvent> result;
    std::lock_guard<std::mutex> lock(eventMutex_);
    result.reserve(events_.size());
    while (!events_.empty()) {
        result.push_back(std::move(events_.front()));
        events_.pop_front();
    }
    return result;
}

BackendStatus DmaWorker::Status() const
{
    std::lock_guard<std::mutex> lock(statusMutex_);
    return status_;
}

void DmaWorker::ThreadMain()
{
    std::unique_ptr<DMA> dma;
    try {
        SetStatus({ BackendState::Starting, "Initializing StrataDMA" });
        dma = std::make_unique<DMA>();
        dma_ = dma.get();
        InitializeBackend();

        if (Status().IsReady()) {
            Command initialRefresh;
            initialRefresh.kind = CommandKind::RefreshProcesses;
            initialRefresh.generation = NextGeneration();
            processGeneration_.store(initialRefresh.generation);
            RefreshProcesses(initialRefresh);
        }

        for (;;) {
            Command command;
            {
                std::unique_lock<std::mutex> lock(commandMutex_);
                commandReady_.wait(lock, [this] {
                    return stopping_ || !commands_.empty();
                });
                if (stopping_) {
                    break;
                }
                command = std::move(commands_.front());
                commands_.pop_front();
            }

            busy_.store(true);
            try {
                Execute(command);
            } catch (const std::exception& exception) {
                WorkerEvent event;
                event.kind = command.kind == CommandKind::DumpModule
                    ? WorkerEventKind::DumpFailed : WorkerEventKind::Error;
                event.generation = command.generation;
                event.pid = command.pid;
                event.moduleBase = command.module.baseAddress;
                event.moduleName = command.module.name;
                event.outputPath = command.outputPath;
                event.message = exception.what();
                Publish(std::move(event));
            } catch (...) {
                WorkerEvent event;
                event.kind = command.kind == CommandKind::DumpModule
                    ? WorkerEventKind::DumpFailed : WorkerEventKind::Error;
                event.generation = command.generation;
                event.pid = command.pid;
                event.message = "Unexpected backend error";
                Publish(std::move(event));
            }
            busy_.store(false);
        }
    } catch (const std::exception& exception) {
        SetStatus({ BackendState::Error, exception.what() });
    } catch (...) {
        SetStatus({ BackendState::Error,
            "Unable to create the StrataDMA backend" });
    }

    busy_.store(false);
    if (dma_ != nullptr) {
        dma_->Disconnect();
    }
    attachedPid_ = 0;
    dma_ = nullptr;
    dma.reset();
    SetStatus({ BackendState::Stopped, "StrataDMA stopped" });
}

void DmaWorker::InitializeBackend()
{
    std::string runtimeError;
    if (!RuntimeDependenciesAvailable(runtimeError)) {
        SetStatus({ BackendState::RuntimeUnavailable,
            std::move(runtimeError) });
        return;
    }

    DMAInitializationOptions options;
    options.device = "fpga://algo=0";
    options.useMemoryMap = true;
    options.memoryMapPath = memoryMapPath_;
    options.fallbackWithoutMemoryMap = true;
    options.debug = false;
    options.waitForInitialization = false;
    options.initializePlugins = false;

    const auto result = dma_->Initialize(options);
    if (!result) {
        const auto state = LooksLikeMissingRuntime(result.message)
            ? BackendState::RuntimeUnavailable : BackendState::Error;
        SetStatus({ state, ErrorMessage(result,
            "StrataDMA initialization failed") });
        return;
    }
    SetStatus({ BackendState::Ready, "DMA backend connected" });
}

void DmaWorker::Execute(const Command& command)
{
    switch (command.kind) {
    case CommandKind::RefreshProcesses:
        if (command.generation == processGeneration_.load()) {
            RefreshProcesses(command);
        }
        break;
    case CommandKind::SelectProcess:
        if (IsCurrentSelection(command)) {
            SelectAndRefreshModules(command);
        }
        break;
    case CommandKind::RefreshModules:
        if (IsCurrentSelection(command) &&
            command.generation == moduleGeneration_.load()) {
            RefreshModules(command);
        }
        break;
    case CommandKind::DumpModule:
        DumpModule(command);
        break;
    }
}

void DmaWorker::RefreshProcesses(const Command& command)
{
    WorkerEvent event;
    event.generation = command.generation;
    event.backend = Status();
    if (!event.backend.IsReady() || dma_ == nullptr) {
        event.kind = WorkerEventKind::Error;
        event.message = event.backend.message;
        Publish(std::move(event));
        return;
    }

    const auto backend = dma_->GetBackend();
    if (!backend) {
        event.kind = WorkerEventKind::Error;
        event.message = "StrataDMA did not provide a backend";
        Publish(std::move(event));
        return;
    }

    std::vector<DMAProcessInfo> source;
    const auto result = backend->GetProcesses(source);
    if (!result) {
        event.kind = WorkerEventKind::Error;
        event.message = ErrorMessage(result, "Unable to enumerate processes");
        Publish(std::move(event));
        return;
    }

    event.processes.reserve(source.size());
    for (const auto& process : source) {
        if (IsLiveProcess(static_cast<std::uint32_t>(process.pid),
                static_cast<std::uint32_t>(process.state))) {
            event.processes.push_back(ConvertProcess(process));
        }
    }
    SortProcesses(event.processes);

    if (command.generation != processGeneration_.load()) {
        return;
    }
    event.kind = WorkerEventKind::ProcessesUpdated;
    Publish(std::move(event));
}

void DmaWorker::SelectAndRefreshModules(const Command& command)
{
    WorkerEvent event;
    event.generation = command.generation;
    event.pid = command.pid;
    if (command.pid == 0) {
        event.kind = WorkerEventKind::Error;
        event.message = "Select a process with a non-zero PID";
        Publish(std::move(event));
        return;
    }

    std::string error;
    if (!EnsureAttached(command.pid, error)) {
        if (IsCurrentSelection(command)) {
            event.kind = WorkerEventKind::Error;
            event.message = std::move(error);
            Publish(std::move(event));
        }
        return;
    }
    if (!IsCurrentSelection(command)) {
        return;
    }

    event.kind = WorkerEventKind::ProcessSelected;
    event.message = "Attached to PID " + std::to_string(command.pid);
    Publish(event);

    std::vector<ModuleInfo> modules;
    if (!ReadModules(command.pid, modules, error)) {
        if (IsCurrentSelection(command)) {
            event.kind = WorkerEventKind::Error;
            event.message = std::move(error);
            Publish(std::move(event));
        }
        return;
    }
    if (!IsCurrentSelection(command) ||
        command.generation != moduleGeneration_.load()) {
        return;
    }

    event.kind = WorkerEventKind::ModulesUpdated;
    event.message.clear();
    event.modules = std::move(modules);
    Publish(std::move(event));
}

void DmaWorker::RefreshModules(const Command& command)
{
    WorkerEvent event;
    event.generation = command.generation;
    event.pid = command.pid;

    std::string error;
    if (!EnsureAttached(command.pid, error) ||
        !ReadModules(command.pid, event.modules, error)) {
        if (IsCurrentSelection(command) &&
            command.generation == moduleGeneration_.load()) {
            event.kind = WorkerEventKind::Error;
            event.message = std::move(error);
            Publish(std::move(event));
        }
        return;
    }

    if (!IsCurrentSelection(command) ||
        command.generation != moduleGeneration_.load()) {
        return;
    }
    event.kind = WorkerEventKind::ModulesUpdated;
    Publish(std::move(event));
}

void DmaWorker::DumpModule(const Command& command)
{
    WorkerEvent event;
    event.generation = command.generation;
    event.pid = command.pid;
    event.moduleBase = command.module.baseAddress;
    event.moduleName = command.module.name;
    event.outputPath = command.outputPath;

    const auto fail = [this, &event](std::string message) {
        event.kind = WorkerEventKind::DumpFailed;
        event.message = std::move(message);
        Publish(std::move(event));
    };

    if (command.outputPath.empty()) {
        fail("Choose an output file before dumping");
        return;
    }
    if (command.pid == 0 || command.module.baseAddress == 0 ||
        command.module.name.empty()) {
        fail("The selected process or module is no longer valid");
        return;
    }
    if (!IsCurrentSelection(command)) {
        fail("The process selection changed before the dump started");
        return;
    }

    std::string error;
    if (!EnsureAttached(command.pid, error)) {
        fail(std::move(error));
        return;
    }

    std::vector<ModuleInfo> currentModules;
    if (!ReadModules(command.pid, currentModules, error)) {
        fail(std::move(error));
        return;
    }

    const auto current = std::find_if(currentModules.begin(),
        currentModules.end(), [&command](const ModuleInfo& module) {
            return SameModuleIdentity(module, command.module);
        });
    if (current == currentModules.end()) {
        fail("The module changed or unloaded; refresh the module list");
        return;
    }
    if (!IsCurrentSelection(command)) {
        fail("The process selection changed before the dump started");
        return;
    }

    event.kind = WorkerEventKind::DumpStarted;
    event.message = "Dumping " + current->name;
    Publish(event);

    const auto result = dma_->DumpModule(current->name, command.outputPath);
    if (!result) {
        fail(ErrorMessage(result, "Unable to dump the selected module"));
        return;
    }

    event.kind = WorkerEventKind::DumpSucceeded;
    event.message = "Dumped " + current->name + " to " + command.outputPath;
    Publish(std::move(event));
}

bool DmaWorker::EnsureAttached(std::uint32_t pid, std::string& error)
{
    if (dma_ == nullptr || !Status().IsReady()) {
        error = Status().message;
        if (error.empty()) {
            error = "DMA backend is unavailable";
        }
        return false;
    }
    if (pid == 0) {
        error = "A non-zero PID is required";
        return false;
    }
    if (attachedPid_ == pid && dma_->IsAttached() &&
        static_cast<std::uint32_t>(dma_->GetPID()) == pid) {
        return true;
    }

    const auto result = dma_->Attach(static_cast<DWORD>(pid));
    if (!result) {
        attachedPid_ = 0;
        error = ErrorMessage(result, "Unable to attach to the selected process");
        return false;
    }
    attachedPid_ = pid;
    return true;
}

bool DmaWorker::ReadModules(std::uint32_t pid,
    std::vector<ModuleInfo>& modules, std::string& error)
{
    if (dma_ == nullptr || attachedPid_ != pid || !dma_->IsAttached()) {
        error = "DMA is not attached to the selected process";
        return false;
    }

    const auto refreshed = dma_->RefreshProcess();
    if (!refreshed) {
        error = ErrorMessage(refreshed,
            "Unable to refresh the selected process");
        return false;
    }

    const auto backend = dma_->GetBackend();
    if (!backend) {
        error = "StrataDMA did not provide a backend";
        return false;
    }

    std::vector<DMAModuleInfo> source;
    const auto result = backend->GetModules(static_cast<DWORD>(pid), source);
    if (!result) {
        error = ErrorMessage(result, "Unable to enumerate process modules");
        return false;
    }

    modules.clear();
    modules.reserve(source.size());
    for (const auto& module : source) {
        auto converted = ConvertModule(module);
        if (converted.baseAddress != 0 && !converted.name.empty()) {
            modules.push_back(std::move(converted));
        }
    }
    SortModules(modules);
    return true;
}

bool DmaWorker::IsCurrentSelection(const Command& command) const noexcept
{
    return command.pid != 0 && command.pid == requestedPid_.load() &&
        command.selectionGeneration == selectionGeneration_.load();
}

std::uint64_t DmaWorker::NextGeneration() noexcept
{
    return generation_.fetch_add(1) + 1;
}

void DmaWorker::Enqueue(Command command)
{
    Start();
    {
        std::lock_guard<std::mutex> lock(commandMutex_);
        if (stopping_) {
            return;
        }
        commands_.push_back(std::move(command));
    }
    commandReady_.notify_one();
}

void DmaWorker::Publish(WorkerEvent event)
{
    std::lock_guard<std::mutex> lock(eventMutex_);
    events_.push_back(std::move(event));
}

void DmaWorker::SetStatus(BackendStatus status)
{
    {
        std::lock_guard<std::mutex> lock(statusMutex_);
        status_ = status;
    }

    WorkerEvent event;
    event.kind = WorkerEventKind::BackendStatusChanged;
    event.generation = generation_.load();
    event.backend = std::move(status);
    event.message = event.backend.message;
    Publish(std::move(event));
}

} // namespace dma_dumper
