#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace dma_dumper {

struct RuntimeFiles {
    std::filesystem::path directory;
    bool vmmAvailable = false;
    bool leechCoreAvailable = false;
    bool infoDatabaseAvailable = false;

    bool IsReady() const noexcept
    {
        return vmmAvailable && leechCoreAvailable;
    }

    std::vector<std::string> MissingRequiredFiles() const;
};

RuntimeFiles InspectRuntimeFiles();

std::string Utf8FromWide(std::wstring_view value);
std::wstring WideFromUtf8(std::string_view value);
void ShowFatalError(std::string_view title, std::string_view message);

enum class SaveDialogResult {
    Selected,
    Cancelled,
    Failed,
};

class Platform final {
public:
    Platform();
    ~Platform();

    Platform(const Platform&) = delete;
    Platform& operator=(const Platform&) = delete;
    Platform(Platform&&) = delete;
    Platform& operator=(Platform&&) = delete;

    bool Initialize(std::wstring title, int width, int height,
        std::string& error);
    int Run(const std::function<void()>& drawFrame);

    SaveDialogResult ShowSaveFileDialog(std::string_view suggestedFileName,
        std::filesystem::path& selectedPath, std::string& error) const;

    void RequestClose();
    bool IsForeground() const noexcept;
    float DpiScale() const noexcept;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace dma_dumper
