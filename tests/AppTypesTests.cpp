#include "AppTypes.h"

#include <iostream>
#include <string_view>
#include <vector>

namespace {

int failures = 0;

void Check(bool condition, std::string_view description)
{
    if (!condition) {
        std::cerr << "FAILED: " << description << '\n';
        ++failures;
    }
}

void TestLiveProcessFilter()
{
    Check(dma_dumper::IsLiveProcess(412, 0),
        "a non-zero PID in state zero is live");
    Check(!dma_dumper::IsLiveProcess(0, 0),
        "the synthetic PID zero entry is hidden");
    Check(!dma_dumper::IsLiveProcess(412, 1),
        "a terminated process-map entry is hidden");
}

void TestNames()
{
    using namespace dma_dumper;
    Check(FileNameFromPath(R"(C:\Windows\System32\notepad.exe)") ==
            "notepad.exe",
        "Windows paths yield a file name");
    Check(FileNameFromPath("/windows/system32/kernel32.dll") ==
            "kernel32.dll",
        "forward-slash paths yield a file name");
    Check(PreferredProcessName("explorer.exe", "ignored") == "explorer.exe",
        "the short process name is preferred");
    Check(PreferredProcessName("", R"(C:\Tools\worker.exe)") == "worker.exe",
        "the long name provides a fallback");
    Check(PreferredProcessName("", "") == "Unknown process",
        "an unnamed entry has a useful label");
}

void TestDumpFileNames()
{
    using namespace dma_dumper;
    Check(SanitizeFileName("bad:name?.dll. ") == "bad_name_.dll",
        "invalid and trailing Windows filename characters are removed");
    Check(SanitizeFileName("CON.txt") == "_CON.txt",
        "reserved Windows device names are escaped");
    Check(SanitizeFileName("***") == "___",
        "an all-invalid filename remains usable");

    ModuleInfo module;
    module.name = "client.dll";
    module.baseAddress = 0x7ff600000000ULL;
    Check(DefaultDumpFileName(module) ==
            "client_0x7FF600000000.dll",
        "the dump filename includes the module base and extension");

    module.name.clear();
    module.path = R"(C:\Target\image)";
    module.baseAddress = 0x140000000ULL;
    Check(DefaultDumpFileName(module) == "image_0x140000000.bin",
        "extensionless modules use a binary extension");
}

void TestIdentityAndOrdering()
{
    using namespace dma_dumper;
    ModuleInfo first;
    first.name = "Client.DLL";
    first.baseAddress = 0x1000;
    ModuleInfo same = first;
    same.name = "client.dll";
    Check(SameModuleIdentity(first, same),
        "module identity compares names without ASCII case");
    same.baseAddress = 0x2000;
    Check(!SameModuleIdentity(first, same),
        "module identity includes the base address");

    std::vector<ProcessInfo> processes(3);
    processes[0].name = "zeta.exe";
    processes[0].pid = 8;
    processes[1].name = "Alpha.exe";
    processes[1].pid = 9;
    processes[2].name = "alpha.exe";
    processes[2].pid = 4;
    SortProcesses(processes);
    Check(processes[0].pid == 4 && processes[1].pid == 9 &&
            processes[2].pid == 8,
        "processes sort by case-insensitive name then PID");

    std::vector<ModuleInfo> modules(3);
    modules[0].name = "z.dll";
    modules[0].baseAddress = 0x1000;
    modules[1].name = "A.dll";
    modules[1].baseAddress = 0x3000;
    modules[2].name = "a.dll";
    modules[2].baseAddress = 0x2000;
    SortModules(modules);
    Check(modules[0].baseAddress == 0x2000 &&
            modules[1].baseAddress == 0x3000 &&
            modules[2].baseAddress == 0x1000,
        "modules sort by case-insensitive name then base");
}

} // namespace

int main()
{
    TestLiveProcessFilter();
    TestNames();
    TestDumpFileNames();
    TestIdentityAndOrdering();

    if (failures != 0) {
        std::cerr << failures << " AppTypes test(s) failed\n";
        return 1;
    }
    std::cout << "All AppTypes tests passed\n";
    return 0;
}
