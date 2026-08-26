#include "DmaWorker.h"
#include "Platform.h"
#include "Ui.h"

#include <Windows.h>

#include <exception>
#include <string>

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int)
{
    using namespace dma_dumper;

    try {
        Platform platform;
        std::string initializationError;
        if (!platform.Initialize(L"StrataDump", 1180, 720,
                initializationError)) {
            ShowFatalError("StrataDump", initializationError);
            return 1;
        }

        DmaWorker worker;
        Ui ui(worker, InspectRuntimeFiles());
        ui.Start();

        const int result = platform.Run([&ui, &platform] {
            ui.Render(platform);
        });
        worker.Stop();

        if (result == 2) {
            ShowFatalError("StrataDump",
                "The display surface could not be resized.");
        } else if (result == 3) {
            ShowFatalError("StrataDump",
                "The Direct3D device was lost. Restart the application.");
        }
        return result;
    } catch (const std::exception& exception) {
        ShowFatalError("StrataDump", exception.what());
    } catch (...) {
        ShowFatalError("StrataDump", "An unexpected error occurred.");
    }
    return 1;
}
