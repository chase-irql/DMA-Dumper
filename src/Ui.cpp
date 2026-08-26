#include "Ui.h"

#include "AppTypes.h"
#include "DmaWorker.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace dma_dumper {
namespace {

constexpr float kCompactBreakpoint = 820.0f;

struct Palette {
    ImVec4 canvas;
    ImVec4 surface;
    ImVec4 raised;
    ImVec4 hover;
    ImVec4 active;
    ImVec4 border;
    ImVec4 text;
    ImVec4 textMuted;
    ImVec4 textDisabled;
    ImVec4 accent;
    ImVec4 accentHover;
    ImVec4 success;
    ImVec4 warning;
    ImVec4 error;
};

const Palette& Colors()
{
    static const Palette colors{
        ImVec4(0.035f, 0.043f, 0.055f, 1.0f),
        ImVec4(0.055f, 0.071f, 0.094f, 1.0f),
        ImVec4(0.082f, 0.110f, 0.145f, 1.0f),
        ImVec4(0.110f, 0.157f, 0.204f, 1.0f),
        ImVec4(0.133f, 0.200f, 0.275f, 1.0f),
        ImVec4(0.145f, 0.192f, 0.247f, 1.0f),
        ImVec4(0.910f, 0.933f, 0.961f, 1.0f),
        ImVec4(0.565f, 0.627f, 0.702f, 1.0f),
        ImVec4(0.369f, 0.416f, 0.471f, 1.0f),
        ImVec4(0.427f, 0.655f, 1.000f, 1.0f),
        ImVec4(0.514f, 0.714f, 1.000f, 1.0f),
        ImVec4(0.349f, 0.769f, 0.541f, 1.0f),
        ImVec4(0.902f, 0.682f, 0.361f, 1.0f),
        ImVec4(0.945f, 0.443f, 0.443f, 1.0f),
    };
    return colors;
}

void ApplyTheme(float scale)
{
    ImGuiStyle& style = ImGui::GetStyle();
    // Always scale from pristine metrics so repeated DPI changes cannot
    // compound padding, rounding, or target sizes.
    style = ImGuiStyle{};
    ImGui::StyleColorsDark();
    const Palette& colors = Colors();
    const float dpiScale = (std::max)(scale, 0.75f);

    style.WindowPadding = ImVec2(18.0f, 16.0f);
    style.FramePadding = ImVec2(10.0f, 7.0f);
    style.CellPadding = ImVec2(10.0f, 7.0f);
    style.ItemSpacing = ImVec2(10.0f, 9.0f);
    style.ItemInnerSpacing = ImVec2(7.0f, 6.0f);
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;
    style.WindowRounding = 0.0f;
    style.ChildRounding = 8.0f;
    style.FrameRounding = 6.0f;
    style.PopupRounding = 7.0f;
    style.ScrollbarRounding = 8.0f;
    style.GrabRounding = 5.0f;
    style.TabRounding = 6.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.TabBorderSize = 0.0f;
    style.WindowBorderSize = 0.0f;
    style.DisabledAlpha = 0.55f;
    style.FontScaleDpi = dpiScale;

    style.Colors[ImGuiCol_Text] = colors.text;
    style.Colors[ImGuiCol_TextDisabled] = colors.textDisabled;
    style.Colors[ImGuiCol_WindowBg] = colors.canvas;
    style.Colors[ImGuiCol_ChildBg] = colors.surface;
    style.Colors[ImGuiCol_PopupBg] = colors.raised;
    style.Colors[ImGuiCol_Border] = colors.border;
    style.Colors[ImGuiCol_FrameBg] = colors.raised;
    style.Colors[ImGuiCol_FrameBgHovered] = colors.hover;
    style.Colors[ImGuiCol_FrameBgActive] = colors.active;
    style.Colors[ImGuiCol_TitleBg] = colors.canvas;
    style.Colors[ImGuiCol_TitleBgActive] = colors.canvas;
    style.Colors[ImGuiCol_Button] = colors.raised;
    style.Colors[ImGuiCol_ButtonHovered] = colors.hover;
    style.Colors[ImGuiCol_ButtonActive] = colors.active;
    style.Colors[ImGuiCol_Header] =
        ImVec4(colors.accent.x, colors.accent.y, colors.accent.z, 0.18f);
    style.Colors[ImGuiCol_HeaderHovered] = colors.hover;
    style.Colors[ImGuiCol_HeaderActive] = colors.active;
    style.Colors[ImGuiCol_Tab] = colors.surface;
    style.Colors[ImGuiCol_TabHovered] = colors.hover;
    style.Colors[ImGuiCol_TabSelected] = colors.raised;
    style.Colors[ImGuiCol_TabSelectedOverline] = colors.accent;
    style.Colors[ImGuiCol_TableHeaderBg] = colors.raised;
    style.Colors[ImGuiCol_TableRowBgAlt] =
        ImVec4(1.0f, 1.0f, 1.0f, 0.018f);
    style.Colors[ImGuiCol_Separator] = colors.border;
    style.Colors[ImGuiCol_SeparatorHovered] = colors.accent;
    style.Colors[ImGuiCol_SeparatorActive] = colors.accent;
    style.Colors[ImGuiCol_CheckMark] = colors.accent;
    style.Colors[ImGuiCol_SliderGrab] = colors.accent;
    style.Colors[ImGuiCol_SliderGrabActive] = colors.accentHover;
    style.Colors[ImGuiCol_NavCursor] = colors.accent;

    style.ScaleAllSizes(dpiScale);
}

char LowerAscii(char value) noexcept
{
    return static_cast<char>(std::tolower(
        static_cast<unsigned char>(value)));
}

bool ContainsInsensitive(std::string_view text, std::string_view query)
{
    if (query.empty()) {
        return true;
    }
    if (query.size() > text.size()) {
        return false;
    }
    for (std::size_t offset = 0;
         offset + query.size() <= text.size(); ++offset) {
        bool match = true;
        for (std::size_t index = 0; index < query.size(); ++index) {
            if (LowerAscii(text[offset + index]) != LowerAscii(query[index])) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

std::string FormatAddress(std::uint64_t address)
{
    std::array<char, 24> buffer{};
    std::snprintf(buffer.data(), buffer.size(), "0x%016llX",
        static_cast<unsigned long long>(address));
    return buffer.data();
}

std::string FormatSize(std::uint64_t bytes)
{
    constexpr std::array<const char*, 5> units{
        "B", "KiB", "MiB", "GiB", "TiB"
    };
    double value = static_cast<double>(bytes);
    std::size_t unit = 0;
    while (value >= 1024.0 && unit + 1 < units.size()) {
        value /= 1024.0;
        ++unit;
    }

    std::array<char, 32> buffer{};
    if (unit == 0) {
        std::snprintf(buffer.data(), buffer.size(), "%llu B",
            static_cast<unsigned long long>(bytes));
    } else {
        std::snprintf(buffer.data(), buffer.size(),
            value >= 10.0 ? "%.0f %s" : "%.1f %s", value, units[unit]);
    }
    return buffer.data();
}

const char* BackendLabel(BackendState state) noexcept
{
    switch (state) {
    case BackendState::Starting:
        return "Connecting";
    case BackendState::Ready:
        return "Ready";
    case BackendState::RuntimeUnavailable:
        return "Runtime missing";
    case BackendState::Error:
        return "Error";
    case BackendState::Stopped:
        return "Stopped";
    }
    return "Unknown";
}

ImVec4 BackendColor(BackendState state)
{
    switch (state) {
    case BackendState::Ready:
        return Colors().success;
    case BackendState::Starting:
        return Colors().warning;
    case BackendState::RuntimeUnavailable:
    case BackendState::Error:
        return Colors().error;
    case BackendState::Stopped:
        return Colors().textDisabled;
    }
    return Colors().textDisabled;
}

float StatusBadgeWidth(const BackendStatus& status, float scale)
{
    return ImGui::CalcTextSize(BackendLabel(status.state)).x + 38.0f * scale;
}

void DrawStatusBadge(const BackendStatus& status, float scale)
{
    const char* label = BackendLabel(status.state);
    const float width = StatusBadgeWidth(status, scale);
    const float height = 28.0f * scale;
    const ImVec2 minimum = ImGui::GetCursorScreenPos();
    const ImVec2 maximum(minimum.x + width, minimum.y + height);
    ImGui::Dummy(ImVec2(width, height));

    ImDrawList* drawList = ImGui::GetWindowDrawList();
    drawList->AddRectFilled(minimum, maximum,
        ImGui::GetColorU32(Colors().raised), 999.0f);
    drawList->AddRect(minimum, maximum,
        ImGui::GetColorU32(Colors().border), 999.0f);
    const ImVec4 statusColor = BackendColor(status.state);
    drawList->AddCircleFilled(
        ImVec2(minimum.x + 13.0f * scale,
            minimum.y + height * 0.5f),
        3.5f * scale, ImGui::GetColorU32(statusColor));
    const ImVec2 textSize = ImGui::CalcTextSize(label);
    drawList->AddText(
        ImVec2(minimum.x + 23.0f * scale,
            minimum.y + (height - textSize.y) * 0.5f),
        ImGui::GetColorU32(Colors().text), label);

    if (ImGui::IsItemHovered() && !status.message.empty()) {
        ImGui::SetTooltip("%s", status.message.c_str());
    }
}

void DrawMutedText(std::string_view text)
{
    ImGui::PushStyleColor(ImGuiCol_Text, Colors().textMuted);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

void DrawWrappedText(std::string_view text, const ImVec4& color)
{
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() +
        ImGui::GetContentRegionAvail().x);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

bool ActionButton(const char* label, bool enabled, const char* reason,
    const ImVec2& size = ImVec2(0.0f, 0.0f), bool primary = false)
{
    if (primary) {
        ImGui::PushStyleColor(ImGuiCol_Button, Colors().accent);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, Colors().accentHover);
        ImGui::PushStyleColor(ImGuiCol_ButtonActive,
            ImVec4(0.32f, 0.56f, 0.91f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text,
            ImVec4(0.025f, 0.047f, 0.078f, 1.0f));
    }
    if (!enabled) {
        ImGui::BeginDisabled();
    }
    const bool clicked = ImGui::Button(label, size);
    if (!enabled) {
        ImGui::EndDisabled();
    }
    if (primary) {
        ImGui::PopStyleColor(4);
    }
    if (!enabled && reason != nullptr && reason[0] != '\0' &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", reason);
    }
    return enabled && clicked;
}

void DrawAboutPopup(float scale)
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float maximumWidth = (std::max)(280.0f * scale,
        viewport->WorkSize.x - 36.0f * scale);
    const float popupWidth = (std::min)(500.0f * scale, maximumWidth);
    ImGui::SetNextWindowSize(ImVec2(popupWidth, 0.0f), ImGuiCond_Appearing);

    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings;
    if (!ImGui::BeginPopupModal("About StrataDump##about_modal", nullptr,
            flags)) {
        return;
    }

    ImGui::TextUnformatted("StrataDump");
    DrawMutedText("Copyright (c) 2026 StrataDump contributors.");
    ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));

    DrawMutedText("License");
    DrawWrappedText(
        "Licensed under the GNU Affero General Public License version 3 "
        "or later (AGPL-3.0-or-later).",
        Colors().text);
    ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
    DrawWrappedText(
        "You may copy, redistribute, and modify StrataDump under those "
        "license terms.",
        Colors().textMuted);
    ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
    DrawWrappedText(
        "This program comes with absolutely no warranty, to the extent "
        "permitted by law.",
        Colors().textMuted);

    ImGui::Dummy(ImVec2(0.0f, 5.0f * scale));
    DrawMutedText("Source code and license");
    constexpr const char* sourceUrl =
        "https://github.com/chase-irql/DMA-Dumper";
    DrawWrappedText(sourceUrl, Colors().accentHover);

    ImGui::Dummy(ImVec2(0.0f, 5.0f * scale));
    DrawMutedText("Third-party software");
    DrawWrappedText(
        "See THIRD_PARTY_NOTICES.md distributed with this application "
        "for dependency licenses and attributions.",
        Colors().textMuted);

    ImGui::Dummy(ImVec2(0.0f, 7.0f * scale));
    if (ActionButton("Copy source URL##about_copy", true, nullptr)) {
        ImGui::SetClipboardText(sourceUrl);
    }
    ImGui::SameLine();
    if (ActionButton("Close##about_close", true, nullptr)) {
        ImGui::CloseCurrentPopup();
    }
    ImGui::SetItemDefaultFocus();
    ImGui::EndPopup();
}

void DrawEmptyState(std::string_view title, std::string_view description,
    float scale)
{
    ImGui::BeginChild("##empty_state", ImVec2(0.0f, 0.0f),
        ImGuiChildFlags_None, ImGuiWindowFlags_NoScrollbar);
    const float availableHeight = ImGui::GetContentRegionAvail().y;
    ImGui::Dummy(ImVec2(0.0f,
        (std::min)(availableHeight * 0.24f, 58.0f * scale)));
    ImGui::PushStyleColor(ImGuiCol_Text, Colors().text);
    ImGui::TextUnformatted(title.data(), title.data() + title.size());
    ImGui::PopStyleColor();
    ImGui::Dummy(ImVec2(0.0f, 3.0f * scale));
    DrawWrappedText(description, Colors().textMuted);
    ImGui::EndChild();
}

void DrawInlineMessage(std::string_view label, std::string_view message,
    const ImVec4& color)
{
    if (message.empty()) {
        return;
    }
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(label.data(), label.data() + label.size());
    ImGui::PopStyleColor();
    ImGui::SameLine();
    DrawWrappedText(message, Colors().textMuted);
}

void DrawTableText(std::string_view text, float rowTop, float rowHeight,
    const ImVec4& color)
{
    const float textHeight = ImGui::GetTextLineHeight();
    ImVec2 position = ImGui::GetCursorScreenPos();
    position.y = rowTop + (rowHeight - textHeight) * 0.5f;
    ImGui::SetCursorScreenPos(position);
    ImGui::PushStyleColor(ImGuiCol_Text, color);
    ImGui::TextUnformatted(text.data(), text.data() + text.size());
    ImGui::PopStyleColor();
}

std::string RuntimeMessage(const RuntimeFiles& files)
{
    const auto missing = files.MissingRequiredFiles();
    std::string message = "Place ";
    for (std::size_t index = 0; index < missing.size(); ++index) {
        if (index != 0) {
            message += index + 1 == missing.size() ? " and " : ", ";
        }
        message += missing[index];
    }
    message += " next to StrataDump.exe, then check again.";
    return message;
}

} // namespace

struct Ui::Impl {
    enum class FeedbackKind {
        None,
        Information,
        Success,
        Error,
    };

    struct Feedback {
        FeedbackKind kind = FeedbackKind::None;
        std::string message;
    };

    DmaWorker& worker;
    RuntimeFiles runtimeFiles;
    BackendStatus backendStatus;
    std::vector<ProcessInfo> processes;
    std::vector<ModuleInfo> modules;
    std::vector<std::size_t> filteredProcesses;
    std::vector<std::size_t> filteredModules;
    std::optional<ModuleInfo> selectedModule;
    std::uint32_t selectedPid = 0;
    std::uint64_t latestProcessGeneration = 0;
    std::uint64_t latestModuleGeneration = 0;
    std::array<char, 256> processSearch{};
    std::array<char, 256> moduleSearch{};
    std::string cachedProcessSearch;
    std::string cachedModuleSearch;
    Feedback processFeedback;
    Feedback moduleFeedback;
    bool started = false;
    bool processesLoading = false;
    bool modulesLoading = false;
    bool dumpPending = false;
    bool focusModulesTab = false;
    float appliedDpiScale = 0.0f;

    explicit Impl(DmaWorker& sourceWorker, RuntimeFiles files)
        : worker(sourceWorker), runtimeFiles(std::move(files))
    {
        backendStatus = worker.Status();
    }

    void StartBackend();
    void PollWorker();
    void ApplyEvent(WorkerEvent event);
    void RebuildProcessFilter();
    void RebuildModuleFilter();
    void Select(const ProcessInfo& process);
    void Select(const ModuleInfo& module);
    const ProcessInfo* SelectedProcess() const;
    void DrawShell(Platform& platform, float scale);
    void DrawHeader(float scale);
    void DrawGlobalState(float scale);
    void DrawPanels(Platform& platform, float scale);
    void DrawProcessPanel(float scale);
    void DrawModulePanel(Platform& platform, float scale);
    void DrawProcessTable(float scale);
    void DrawModuleTable(float scale);
    void RequestProcessRefresh();
    void RequestModuleRefresh();
    void RequestDump(Platform& platform);
};

Ui::Ui(DmaWorker& worker, RuntimeFiles runtimeFiles)
    : impl_(std::make_unique<Impl>(worker, std::move(runtimeFiles)))
{
}

Ui::~Ui() = default;

void Ui::Start()
{
    impl_->StartBackend();
}

void Ui::Render(Platform& platform)
{
    impl_->PollWorker();
    const float scale = platform.DpiScale();
    if (std::fabs(scale - impl_->appliedDpiScale) > 0.01f) {
        ApplyTheme(scale);
        impl_->appliedDpiScale = scale;
    }
    impl_->DrawShell(platform, scale);
}

void Ui::Impl::StartBackend()
{
    if (started) {
        return;
    }
    if (!runtimeFiles.IsReady()) {
        backendStatus.state = BackendState::RuntimeUnavailable;
        backendStatus.message = RuntimeMessage(runtimeFiles);
        processesLoading = false;
        return;
    }

    started = true;
    processesLoading = true;
    backendStatus.state = BackendState::Starting;
    backendStatus.message = "Initializing StrataDMA";
    worker.Start();
}

void Ui::Impl::PollWorker()
{
    for (WorkerEvent& event : worker.PollEvents()) {
        ApplyEvent(std::move(event));
    }
}

void Ui::Impl::ApplyEvent(WorkerEvent event)
{
    switch (event.kind) {
    case WorkerEventKind::BackendStatusChanged:
        if (event.backend.state == BackendState::Stopped &&
            (backendStatus.state == BackendState::RuntimeUnavailable ||
                backendStatus.state == BackendState::Error)) {
            processesLoading = false;
            modulesLoading = false;
            dumpPending = false;
            break;
        }
        backendStatus = std::move(event.backend);
        if (backendStatus.state == BackendState::Error ||
            backendStatus.state == BackendState::RuntimeUnavailable ||
            backendStatus.state == BackendState::Stopped) {
            processesLoading = false;
            modulesLoading = false;
            dumpPending = false;
        }
        break;
    case WorkerEventKind::ProcessesUpdated:
        if (event.generation >= latestProcessGeneration) {
            latestProcessGeneration = event.generation;
            processes = std::move(event.processes);
            processesLoading = false;
            processFeedback = {};
            if (selectedPid != 0 && SelectedProcess() == nullptr) {
                selectedPid = 0;
                selectedModule.reset();
                modules.clear();
                modulesLoading = false;
            }
            RebuildProcessFilter();
            RebuildModuleFilter();
        }
        break;
    case WorkerEventKind::ProcessSelected:
        if (event.pid == selectedPid) {
            latestModuleGeneration =
                (std::max)(latestModuleGeneration, event.generation);
            modulesLoading = true;
            moduleFeedback = {};
        }
        break;
    case WorkerEventKind::ModulesUpdated:
        if (event.pid == selectedPid &&
            event.generation >= latestModuleGeneration) {
            latestModuleGeneration = event.generation;
            modules = std::move(event.modules);
            modulesLoading = false;
            moduleFeedback = {};
            if (selectedModule.has_value()) {
                const auto selected = std::find_if(modules.begin(),
                    modules.end(), [this](const ModuleInfo& module) {
                        return SameModuleIdentity(module, *selectedModule);
                    });
                if (selected == modules.end()) {
                    selectedModule.reset();
                } else {
                    selectedModule = *selected;
                }
            }
            RebuildModuleFilter();
        }
        break;
    case WorkerEventKind::DumpStarted:
        dumpPending = true;
        moduleFeedback = { FeedbackKind::Information,
            event.message.empty() ? "Dumping the selected module..." :
                                    std::move(event.message) };
        break;
    case WorkerEventKind::DumpSucceeded:
        dumpPending = false;
        moduleFeedback = { FeedbackKind::Success,
            event.message.empty() ? "Module dump completed." :
                                    std::move(event.message) };
        break;
    case WorkerEventKind::DumpFailed:
        dumpPending = false;
        moduleFeedback = { FeedbackKind::Error,
            event.message.empty() ? "The module could not be dumped." :
                                    std::move(event.message) };
        break;
    case WorkerEventKind::Error:
        if (event.pid != 0 && event.pid == selectedPid) {
            modulesLoading = false;
            moduleFeedback = { FeedbackKind::Error,
                event.message.empty() ? "The operation failed." :
                                        std::move(event.message) };
        } else {
            processesLoading = false;
            processFeedback = { FeedbackKind::Error,
                event.message.empty() ? "The operation failed." :
                                        std::move(event.message) };
        }
        break;
    }
}

void Ui::Impl::RebuildProcessFilter()
{
    cachedProcessSearch = processSearch.data();
    filteredProcesses.clear();
    filteredProcesses.reserve(processes.size());
    for (std::size_t index = 0; index < processes.size(); ++index) {
        const ProcessInfo& process = processes[index];
        const std::string pid = std::to_string(process.pid);
        if (ContainsInsensitive(process.name, cachedProcessSearch) ||
            ContainsInsensitive(process.path, cachedProcessSearch) ||
            ContainsInsensitive(pid, cachedProcessSearch)) {
            filteredProcesses.push_back(index);
        }
    }
}

void Ui::Impl::RebuildModuleFilter()
{
    cachedModuleSearch = moduleSearch.data();
    filteredModules.clear();
    filteredModules.reserve(modules.size());
    for (std::size_t index = 0; index < modules.size(); ++index) {
        const ModuleInfo& module = modules[index];
        const std::string address = FormatAddress(module.baseAddress);
        if (ContainsInsensitive(module.name, cachedModuleSearch) ||
            ContainsInsensitive(module.path, cachedModuleSearch) ||
            ContainsInsensitive(address, cachedModuleSearch)) {
            filteredModules.push_back(index);
        }
    }
}

const ProcessInfo* Ui::Impl::SelectedProcess() const
{
    const auto selected = std::find_if(processes.begin(), processes.end(),
        [this](const ProcessInfo& process) {
            return process.pid == selectedPid;
        });
    return selected == processes.end() ? nullptr : &*selected;
}

void Ui::Impl::Select(const ProcessInfo& process)
{
    if (selectedPid == process.pid && !modules.empty()) {
        return;
    }
    selectedPid = process.pid;
    selectedModule.reset();
    modules.clear();
    RebuildModuleFilter();
    modulesLoading = true;
    moduleFeedback = {};
    latestModuleGeneration = worker.SelectProcess(process.pid);
    focusModulesTab = true;
}

void Ui::Impl::Select(const ModuleInfo& module)
{
    selectedModule = module;
    if (moduleFeedback.kind != FeedbackKind::Error || !dumpPending) {
        moduleFeedback = {};
    }
}

void Ui::Impl::RequestProcessRefresh()
{
    processesLoading = true;
    processFeedback = {};
    latestProcessGeneration = worker.RequestProcessRefresh();
}

void Ui::Impl::RequestModuleRefresh()
{
    modulesLoading = true;
    moduleFeedback = {};
    latestModuleGeneration = worker.RequestModuleRefresh();
}

void Ui::Impl::RequestDump(Platform& platform)
{
    if (!selectedModule.has_value()) {
        return;
    }

    std::filesystem::path output;
    std::string error;
    const SaveDialogResult result = platform.ShowSaveFileDialog(
        DefaultDumpFileName(*selectedModule), output, error);
    if (result == SaveDialogResult::Cancelled) {
        return;
    }
    if (result == SaveDialogResult::Failed) {
        moduleFeedback = { FeedbackKind::Error, std::move(error) };
        return;
    }

    const std::string outputUtf8 = Utf8FromWide(output.native());
    if (outputUtf8.empty()) {
        moduleFeedback = { FeedbackKind::Error,
            "The selected output path cannot be represented as UTF-8." };
        return;
    }

    dumpPending = true;
    moduleFeedback = { FeedbackKind::Information,
        "Waiting to dump " + selectedModule->name + "..." };
    worker.RequestDump(*selectedModule, outputUtf8);
}

void Ui::Impl::DrawShell(Platform& platform, float scale)
{
    ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration |
        ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoBringToFrontOnFocus;

    if (ImGui::Begin("##strata_dump_shell", nullptr, flags)) {
        DrawHeader(scale);
        DrawGlobalState(scale);
        ImGui::Dummy(ImVec2(0.0f, 4.0f * scale));
        DrawPanels(platform, scale);
    }
    ImGui::End();
}

void Ui::Impl::DrawHeader(float scale)
{
    const float lineStart = ImGui::GetCursorPosX();
    const float lineWidth = ImGui::GetContentRegionAvail().x;
    const float badgeWidth = StatusBadgeWidth(backendStatus, scale);
    const float aboutWidth = 62.0f * scale;
    const float controlGap = 8.0f * scale;
    const float controlsWidth = aboutWidth + controlGap + badgeWidth;
    const float titleWidth = ImGui::CalcTextSize("StrataDump").x;

    ImGui::PushStyleColor(ImGuiCol_Text, Colors().accent);
    ImGui::TextUnformatted("STRATA");
    ImGui::PopStyleColor();
    ImGui::SameLine(0.0f, 5.0f * scale);
    ImGui::TextUnformatted("DUMP");

    if (lineWidth >= titleWidth + controlsWidth + 90.0f * scale) {
        ImGui::SameLine(lineStart + lineWidth - controlsWidth);
    } else {
        ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
    }
    if (ActionButton("About##about", true, nullptr,
            ImVec2(aboutWidth, 0.0f))) {
        ImGui::OpenPopup("About StrataDump##about_modal");
    }
    ImGui::SameLine(0.0f, controlGap);
    DrawStatusBadge(backendStatus, scale);

    DrawMutedText("Process and module explorer");
    ImGui::Dummy(ImVec2(0.0f, 5.0f * scale));
    ImGui::Separator();
    DrawAboutPopup(scale);
}

void Ui::Impl::DrawGlobalState(float scale)
{
    if (backendStatus.state == BackendState::Ready) {
        if (!runtimeFiles.infoDatabaseAvailable) {
            ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
            DrawInlineMessage("Notice", "info.db was not found. Module names "
                "remain available, but symbol metadata may be limited.",
                Colors().warning);
        }
        return;
    }

    ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
    const ImVec4 stateColor = BackendColor(backendStatus.state);
    DrawInlineMessage(BackendLabel(backendStatus.state),
        backendStatus.message, stateColor);

    if (backendStatus.state == BackendState::RuntimeUnavailable && !started) {
        ImGui::Dummy(ImVec2(0.0f, 2.0f * scale));
        if (ActionButton("Check again##runtime", true, nullptr)) {
            runtimeFiles = InspectRuntimeFiles();
            backendStatus.message = RuntimeMessage(runtimeFiles);
            if (runtimeFiles.IsReady()) {
                StartBackend();
            }
        }
        ImGui::SameLine();
        const std::string directory = Utf8FromWide(runtimeFiles.directory.native());
        DrawMutedText(directory.empty() ? "Application directory" : directory);
        if (ImGui::IsItemHovered() && !directory.empty()) {
            ImGui::SetTooltip("Runtime files are loaded from this directory.");
        }
    }
}

void Ui::Impl::DrawPanels(Platform& platform, float scale)
{
    const ImVec2 available = ImGui::GetContentRegionAvail();
    const float breakpoint = kCompactBreakpoint * scale;
    if (available.x >= breakpoint) {
        const float gap = 12.0f * scale;
        const float minimumLeft = 300.0f * scale;
        const float maximumLeft = 430.0f * scale;
        const float leftWidth = (std::clamp)(available.x * 0.37f,
            minimumLeft, maximumLeft);

        ImGui::BeginChild("##process_panel", ImVec2(leftWidth, 0.0f),
            ImGuiChildFlags_Borders,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawProcessPanel(scale);
        ImGui::EndChild();

        ImGui::SameLine(0.0f, gap);
        ImGui::BeginChild("##module_panel", ImVec2(0.0f, 0.0f),
            ImGuiChildFlags_Borders,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        DrawModulePanel(platform, scale);
        ImGui::EndChild();
        return;
    }

    if (ImGui::BeginTabBar("##compact_explorer_tabs",
            ImGuiTabBarFlags_None)) {
        if (ImGui::BeginTabItem("Processes##process_tab")) {
            ImGui::BeginChild("##compact_process_panel", ImVec2(0.0f, 0.0f),
                ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse);
            DrawProcessPanel(scale);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }

        const ImGuiTabItemFlags moduleFlags = focusModulesTab
            ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        if (ImGui::BeginTabItem("Modules##module_tab", nullptr,
                moduleFlags)) {
            focusModulesTab = false;
            ImGui::BeginChild("##compact_module_panel", ImVec2(0.0f, 0.0f),
                ImGuiChildFlags_Borders, ImGuiWindowFlags_NoScrollbar |
                    ImGuiWindowFlags_NoScrollWithMouse);
            DrawModulePanel(platform, scale);
            ImGui::EndChild();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

void Ui::Impl::DrawProcessPanel(float scale)
{
    const float lineStart = ImGui::GetCursorPosX();
    const float lineWidth = ImGui::GetContentRegionAvail().x;
    const float buttonWidth = 74.0f * scale;
    ImGui::TextUnformatted("Processes");
    ImGui::SameLine();
    DrawMutedText(std::to_string(processes.size()));

    const bool ready = backendStatus.IsReady();
    const bool refreshEnabled = ready && !processesLoading;
    if (lineWidth > 250.0f * scale) {
        ImGui::SameLine(lineStart + lineWidth - buttonWidth);
    }
    const char* refreshReason = !ready
        ? "The DMA backend is not ready."
        : "A process refresh is already running.";
    if (ActionButton("Refresh##processes", refreshEnabled, refreshReason,
            ImVec2(buttonWidth, 0.0f))) {
        RequestProcessRefresh();
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##process_search",
            "Search name, PID, or path", processSearch.data(),
            processSearch.size())) {
        RebuildProcessFilter();
    }
    if (cachedProcessSearch != processSearch.data()) {
        RebuildProcessFilter();
    }

    if (processFeedback.kind == FeedbackKind::Error) {
        DrawInlineMessage("Process error", processFeedback.message,
            Colors().error);
    }

    if (processes.empty()) {
        if (processesLoading) {
            DrawEmptyState("Loading processes",
                "Reading the live process map from the DMA backend.", scale);
        } else if (!ready) {
            DrawEmptyState("Backend unavailable",
                "Process discovery is disabled until the DMA runtime is ready.",
                scale);
        } else {
            DrawEmptyState("No processes found",
                "The backend did not return any live, addressable processes.",
                scale);
        }
        return;
    }
    if (filteredProcesses.empty()) {
        DrawEmptyState("No matches",
            "Try a process name, executable path, or numeric PID.", scale);
        return;
    }
    DrawProcessTable(scale);
}

void Ui::Impl::DrawModulePanel(Platform& platform, float scale)
{
    const ProcessInfo* process = SelectedProcess();
    const float lineStart = ImGui::GetCursorPosX();
    const float lineWidth = ImGui::GetContentRegionAvail().x;
    const float refreshWidth = 74.0f * scale;
    const float dumpWidth = 112.0f * scale;
    const float actionWidth = refreshWidth + dumpWidth + 8.0f * scale;

    ImGui::TextUnformatted("Modules");
    ImGui::SameLine();
    DrawMutedText(std::to_string(modules.size()));

    const bool ready = backendStatus.IsReady();
    const bool hasProcess = process != nullptr;
    const bool refreshEnabled = ready && hasProcess && !modulesLoading;
    const bool dumpEnabled = ready && hasProcess && selectedModule.has_value() &&
        !dumpPending;
    if (lineWidth > actionWidth + 135.0f * scale) {
        ImGui::SameLine(lineStart + lineWidth - actionWidth);
    }
    const char* refreshReason = !ready
        ? "The DMA backend is not ready."
        : (!hasProcess ? "Select a process first."
                       : "A module refresh is already running.");
    if (ActionButton("Refresh##modules", refreshEnabled, refreshReason,
            ImVec2(refreshWidth, 0.0f))) {
        RequestModuleRefresh();
    }
    ImGui::SameLine(0.0f, 8.0f * scale);
    const char* dumpReason = !ready
        ? "The DMA backend is not ready."
        : (!hasProcess
                ? "Select a process first."
                : (!selectedModule.has_value()
                        ? "Select a module to enable dumping."
                        : "A module dump is already running."));
    if (ActionButton(dumpPending ? "Dumping...##dump" :
                                   "Dump module##dump",
            dumpEnabled, dumpReason, ImVec2(dumpWidth, 0.0f), true)) {
        RequestDump(platform);
    }

    if (process != nullptr) {
        const std::string context = process->name + "  |  PID " +
            std::to_string(process->pid);
        DrawMutedText(context);
        if (ImGui::IsItemHovered() && !process->path.empty()) {
            ImGui::SetTooltip("%s", process->path.c_str());
        }
    } else {
        DrawMutedText("Select a process to inspect its loaded modules.");
    }

    ImGui::SetNextItemWidth(-FLT_MIN);
    if (ImGui::InputTextWithHint("##module_search",
            "Search name, address, or path", moduleSearch.data(),
            moduleSearch.size())) {
        RebuildModuleFilter();
    }
    if (cachedModuleSearch != moduleSearch.data()) {
        RebuildModuleFilter();
    }

    switch (moduleFeedback.kind) {
    case FeedbackKind::Information:
        DrawInlineMessage("In progress", moduleFeedback.message,
            Colors().warning);
        break;
    case FeedbackKind::Success:
        DrawInlineMessage("Complete", moduleFeedback.message,
            Colors().success);
        break;
    case FeedbackKind::Error:
        DrawInlineMessage("Module error", moduleFeedback.message,
            Colors().error);
        break;
    case FeedbackKind::None:
        break;
    }

    if (!hasProcess) {
        DrawEmptyState("No process selected",
            "Choose a process from the list to load its module map.", scale);
        return;
    }
    if (modules.empty()) {
        if (modulesLoading) {
            DrawEmptyState("Loading modules",
                "Attaching to the selected process and reading its module map.",
                scale);
        } else {
            DrawEmptyState("No modules found",
                "Refresh the list or choose another running process.", scale);
        }
        return;
    }
    if (filteredModules.empty()) {
        DrawEmptyState("No matches",
            "Try a module name, full path, or hexadecimal base address.",
            scale);
        return;
    }
    DrawModuleTable(scale);
}

void Ui::Impl::DrawProcessTable(float scale)
{
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
    if (!ImGui::BeginTable("##process_table", 4, flags, ImVec2(0.0f, 0.0f))) {
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Process", ImGuiTableColumnFlags_WidthStretch,
        2.2f);
    ImGui::TableSetupColumn("PID", ImGuiTableColumnFlags_WidthFixed,
        66.0f * scale);
    ImGui::TableSetupColumn("Session", ImGuiTableColumnFlags_WidthFixed,
        66.0f * scale);
    ImGui::TableSetupColumn("Arch", ImGuiTableColumnFlags_WidthFixed,
        54.0f * scale);
    ImGui::TableHeadersRow();

    const float rowHeight = 36.0f * scale;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(filteredProcesses.size()), rowHeight);
    while (clipper.Step()) {
        for (int visibleIndex = clipper.DisplayStart;
             visibleIndex < clipper.DisplayEnd; ++visibleIndex) {
            const ProcessInfo& process =
                processes[filteredProcesses[static_cast<std::size_t>(
                    visibleIndex)]];
            ImGui::TableNextRow(ImGuiTableRowFlags_None, rowHeight);
            ImGui::TableSetColumnIndex(0);
            const float rowTop = ImGui::GetCursorScreenPos().y;
            ImGui::PushID(static_cast<int>(process.pid));
            const bool selected = process.pid == selectedPid;
            if (ImGui::Selectable("##process_row", selected,
                    ImGuiSelectableFlags_SpanAllColumns,
                    ImVec2(0.0f, rowHeight))) {
                Select(process);
            }
            const bool hovered = ImGui::IsItemHovered();
            ImVec2 namePosition = ImGui::GetCursorScreenPos();
            namePosition.x += 8.0f * scale;
            namePosition.y = rowTop +
                (rowHeight - ImGui::GetTextLineHeight()) * 0.5f;
            ImGui::SetCursorScreenPos(namePosition);
            ImGui::TextUnformatted(process.name.c_str());

            ImGui::TableSetColumnIndex(1);
            DrawTableText(std::to_string(process.pid), rowTop, rowHeight,
                Colors().textMuted);
            ImGui::TableSetColumnIndex(2);
            DrawTableText(std::to_string(process.sessionId), rowTop, rowHeight,
                Colors().textMuted);
            ImGui::TableSetColumnIndex(3);
            DrawTableText(process.wow64 ? "x86" : "x64", rowTop, rowHeight,
                Colors().textMuted);

            if (hovered) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(process.name.c_str());
                ImGui::Text("PID %u  |  Session %u  |  %s", process.pid,
                    process.sessionId, process.wow64 ? "x86" : "x64");
                if (!process.path.empty()) {
                    ImGui::Separator();
                    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 36.0f);
                    ImGui::TextUnformatted(process.path.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::EndTooltip();
            }
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

void Ui::Impl::DrawModuleTable(float scale)
{
    constexpr ImGuiTableFlags flags = ImGuiTableFlags_BordersInnerH |
        ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
        ImGuiTableFlags_SizingStretchProp | ImGuiTableFlags_NoSavedSettings;
    if (!ImGui::BeginTable("##module_table", 4, flags, ImVec2(0.0f, 0.0f))) {
        return;
    }

    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Module", ImGuiTableColumnFlags_WidthStretch,
        2.4f);
    ImGui::TableSetupColumn("Base address",
        ImGuiTableColumnFlags_WidthFixed, 150.0f * scale);
    ImGui::TableSetupColumn("Image size", ImGuiTableColumnFlags_WidthFixed,
        88.0f * scale);
    ImGui::TableSetupColumn("Arch", ImGuiTableColumnFlags_WidthFixed,
        54.0f * scale);
    ImGui::TableHeadersRow();

    const float rowHeight = 36.0f * scale;
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(filteredModules.size()), rowHeight);
    while (clipper.Step()) {
        for (int visibleIndex = clipper.DisplayStart;
             visibleIndex < clipper.DisplayEnd; ++visibleIndex) {
            const ModuleInfo& module =
                modules[filteredModules[static_cast<std::size_t>(
                    visibleIndex)]];
            ImGui::TableNextRow(ImGuiTableRowFlags_None, rowHeight);
            ImGui::TableSetColumnIndex(0);
            const float rowTop = ImGui::GetCursorScreenPos().y;
            ImGui::PushID(static_cast<int>(module.baseAddress >> 32U));
            ImGui::PushID(static_cast<int>(module.baseAddress & 0xFFFFFFFFU));
            const bool selected = selectedModule.has_value() &&
                SameModuleIdentity(module, *selectedModule);
            if (ImGui::Selectable("##module_row", selected,
                    ImGuiSelectableFlags_SpanAllColumns,
                    ImVec2(0.0f, rowHeight))) {
                Select(module);
            }
            const bool hovered = ImGui::IsItemHovered();
            ImVec2 namePosition = ImGui::GetCursorScreenPos();
            namePosition.x += 8.0f * scale;
            namePosition.y = rowTop +
                (rowHeight - ImGui::GetTextLineHeight()) * 0.5f;
            ImGui::SetCursorScreenPos(namePosition);
            ImGui::TextUnformatted(module.name.c_str());

            ImGui::TableSetColumnIndex(1);
            DrawTableText(FormatAddress(module.baseAddress), rowTop, rowHeight,
                Colors().textMuted);
            ImGui::TableSetColumnIndex(2);
            DrawTableText(FormatSize(module.imageSize), rowTop, rowHeight,
                Colors().textMuted);
            ImGui::TableSetColumnIndex(3);
            DrawTableText(module.wow64 ? "x86" : "x64", rowTop, rowHeight,
                Colors().textMuted);

            if (hovered) {
                ImGui::BeginTooltip();
                ImGui::TextUnformatted(module.name.c_str());
                ImGui::Text("Base %s  |  Image %s  |  Raw %s",
                    FormatAddress(module.baseAddress).c_str(),
                    FormatSize(module.imageSize).c_str(),
                    FormatSize(module.rawFileSize).c_str());
                if (!module.path.empty()) {
                    ImGui::Separator();
                    ImGui::PushTextWrapPos(ImGui::GetFontSize() * 38.0f);
                    ImGui::TextUnformatted(module.path.c_str());
                    ImGui::PopTextWrapPos();
                }
                ImGui::EndTooltip();
            }
            ImGui::PopID();
            ImGui::PopID();
        }
    }
    ImGui::EndTable();
}

} // namespace dma_dumper
