#include "AppTypes.h"

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <sstream>
#include <string_view>

namespace dma_dumper {
namespace {

char LowerAscii(char value) noexcept
{
    const auto byte = static_cast<unsigned char>(value);
    return static_cast<char>(std::tolower(byte));
}

int CompareCaseInsensitive(std::string_view lhs, std::string_view rhs) noexcept
{
    const auto count = (std::min)(lhs.size(), rhs.size());
    for (std::size_t index = 0; index < count; ++index) {
        const char left = LowerAscii(lhs[index]);
        const char right = LowerAscii(rhs[index]);
        if (left < right) {
            return -1;
        }
        if (left > right) {
            return 1;
        }
    }
    if (lhs.size() < rhs.size()) {
        return -1;
    }
    if (lhs.size() > rhs.size()) {
        return 1;
    }
    return 0;
}

bool IsReservedDeviceName(std::string_view name) noexcept
{
    const auto dot = name.find('.');
    const auto stem = name.substr(0, dot);
    std::string lowered;
    lowered.reserve(stem.size());
    for (const char value : stem) {
        lowered.push_back(LowerAscii(value));
    }

    if (lowered == "con" || lowered == "prn" || lowered == "aux" ||
        lowered == "nul") {
        return true;
    }
    if (lowered.size() == 4 &&
        (lowered.compare(0, 3, "com") == 0 ||
            lowered.compare(0, 3, "lpt") == 0)) {
        return lowered[3] >= '1' && lowered[3] <= '9';
    }
    return false;
}

} // namespace

bool IsLiveProcess(std::uint32_t pid, std::uint32_t state) noexcept
{
    return pid != 0 && state == 0;
}

std::string FileNameFromPath(const std::string& path)
{
    const auto separator = path.find_last_of("/\\");
    if (separator == std::string::npos) {
        return path;
    }
    return path.substr(separator + 1);
}

std::string PreferredProcessName(const std::string& name,
    const std::string& longName)
{
    if (!name.empty()) {
        return name;
    }
    const auto fileName = FileNameFromPath(longName);
    return fileName.empty() ? std::string("Unknown process") : fileName;
}

std::string SanitizeFileName(const std::string& name)
{
    std::string result;
    result.reserve(name.size());
    constexpr std::string_view invalid = "<>:\"/\\|?*";
    for (const char value : name) {
        const auto byte = static_cast<unsigned char>(value);
        if (byte < 32 || invalid.find(value) != std::string_view::npos) {
            result.push_back('_');
        } else {
            result.push_back(value);
        }
    }

    while (!result.empty() &&
        (result.back() == ' ' || result.back() == '.')) {
        result.pop_back();
    }
    if (result.empty()) {
        result = "module";
    }
    if (IsReservedDeviceName(result)) {
        result.insert(result.begin(), '_');
    }
    return result;
}

std::string DefaultDumpFileName(const ModuleInfo& module)
{
    std::string fileName = module.name;
    if (fileName.empty()) {
        fileName = FileNameFromPath(module.path);
    }
    fileName = SanitizeFileName(fileName);

    const auto dot = fileName.find_last_of('.');
    const bool hasExtension = dot != std::string::npos && dot != 0;
    const std::string stem = hasExtension ? fileName.substr(0, dot) : fileName;
    const std::string extension = hasExtension ? fileName.substr(dot) : ".bin";

    std::ostringstream stream;
    stream << stem << "_0x" << std::hex << std::uppercase
           << module.baseAddress << extension;
    return stream.str();
}

bool SameModuleIdentity(const ModuleInfo& lhs, const ModuleInfo& rhs) noexcept
{
    return lhs.baseAddress == rhs.baseAddress &&
        CompareCaseInsensitive(lhs.name, rhs.name) == 0;
}

void SortProcesses(std::vector<ProcessInfo>& processes)
{
    std::stable_sort(processes.begin(), processes.end(),
        [](const ProcessInfo& lhs, const ProcessInfo& rhs) {
            const int nameOrder = CompareCaseInsensitive(lhs.name, rhs.name);
            if (nameOrder != 0) {
                return nameOrder < 0;
            }
            return lhs.pid < rhs.pid;
        });
}

void SortModules(std::vector<ModuleInfo>& modules)
{
    std::stable_sort(modules.begin(), modules.end(),
        [](const ModuleInfo& lhs, const ModuleInfo& rhs) {
            const int nameOrder = CompareCaseInsensitive(lhs.name, rhs.name);
            if (nameOrder != 0) {
                return nameOrder < 0;
            }
            return lhs.baseAddress < rhs.baseAddress;
        });
}

} // namespace dma_dumper
