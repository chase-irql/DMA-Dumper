#include "Platform.h"

#include <backends/imgui_impl_dx11.h>
#include <backends/imgui_impl_win32.h>
#include <imgui.h>

#include <Windows.h>
#include <commdlg.h>
#include <d3d11.h>
#include <dwmapi.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <iomanip>
#include <sstream>
#include <system_error>
#include <utility>

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND window,
    UINT message, WPARAM wParam, LPARAM lParam);

namespace dma_dumper {
namespace {

constexpr wchar_t kWindowClassName[] = L"StrataDumpWindow";
constexpr int kMinimumClientWidth = 680;
constexpr int kMinimumClientHeight = 500;

std::filesystem::path ExecutableDirectory()
{
    std::wstring buffer(512, L'\0');
    for (;;) {
        const DWORD copied = GetModuleFileNameW(nullptr, buffer.data(),
            static_cast<DWORD>(buffer.size()));
        if (copied == 0) {
            std::error_code error;
            return std::filesystem::current_path(error);
        }
        if (copied < buffer.size() - 1) {
            buffer.resize(copied);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2);
    }
}

bool IsRegularFile(const std::filesystem::path& path) noexcept
{
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

std::string HexError(unsigned long value)
{
    std::ostringstream stream;
    stream << "0x" << std::uppercase << std::hex << value;
    return stream.str();
}

void EnableDarkTitleBar(HWND window)
{
    const BOOL enabled = TRUE;
    constexpr DWORD immersiveDarkMode = 20;
    constexpr DWORD immersiveDarkModeBefore20H1 = 19;
    if (FAILED(DwmSetWindowAttribute(window, immersiveDarkMode, &enabled,
            sizeof(enabled)))) {
        DwmSetWindowAttribute(window, immersiveDarkModeBefore20H1, &enabled,
            sizeof(enabled));
    }
}

} // namespace

struct Platform::Impl {
    HINSTANCE instance = nullptr;
    HWND window = nullptr;
    WNDCLASSEXW windowClass{};
    ID3D11Device* device = nullptr;
    ID3D11DeviceContext* deviceContext = nullptr;
    IDXGISwapChain* swapChain = nullptr;
    ID3D11RenderTargetView* renderTarget = nullptr;
    bool classRegistered = false;
    bool contextCreated = false;
    bool win32BackendInitialized = false;
    bool dx11BackendInitialized = false;
    bool initialized = false;
    bool minimized = false;
    bool quitRequested = false;
    UINT pendingWidth = 0;
    UINT pendingHeight = 0;
    float dpiScale = 1.0f;

    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message,
        WPARAM wParam, LPARAM lParam);

    bool CreateDevice(std::string& error);
    bool CreateRenderTarget(std::string& error);
    void DestroyRenderTarget() noexcept;
    void DestroyDevice() noexcept;
    void Shutdown() noexcept;
};

std::vector<std::string> RuntimeFiles::MissingRequiredFiles() const
{
    std::vector<std::string> files;
    if (!vmmAvailable) {
        files.emplace_back("vmm.dll");
    }
    if (!leechCoreAvailable) {
        files.emplace_back("leechcore.dll");
    }
    return files;
}

RuntimeFiles InspectRuntimeFiles()
{
    RuntimeFiles files;
    files.directory = ExecutableDirectory();
    files.vmmAvailable = IsRegularFile(files.directory / L"vmm.dll");
    files.leechCoreAvailable =
        IsRegularFile(files.directory / L"leechcore.dll");
    files.infoDatabaseAvailable = IsRegularFile(files.directory / L"info.db");
    return files;
}

std::string Utf8FromWide(std::wstring_view value)
{
    if (value.empty()) {
        return {};
    }
    const int length = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0, nullptr,
        nullptr);
    if (length <= 0) {
        return {};
    }
    std::string result(static_cast<std::size_t>(length), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), result.data(), length, nullptr,
            nullptr) <= 0) {
        return {};
    }
    return result;
}

std::wstring WideFromUtf8(std::string_view value)
{
    if (value.empty()) {
        return {};
    }
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS,
        value.data(), static_cast<int>(value.size()), nullptr, 0);
    if (length <= 0) {
        return {};
    }
    std::wstring result(static_cast<std::size_t>(length), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
            static_cast<int>(value.size()), result.data(), length) <= 0) {
        return {};
    }
    return result;
}

void ShowFatalError(std::string_view title, std::string_view message)
{
    const std::wstring wideTitle = WideFromUtf8(title);
    const std::wstring wideMessage = WideFromUtf8(message);
    MessageBoxW(nullptr, wideMessage.c_str(), wideTitle.c_str(),
        MB_OK | MB_ICONERROR | MB_TASKMODAL);
}

Platform::Platform()
    : impl_(std::make_unique<Impl>())
{
}

Platform::~Platform()
{
    impl_->Shutdown();
}

bool Platform::Impl::CreateRenderTarget(std::string& error)
{
    ID3D11Texture2D* backBuffer = nullptr;
    const HRESULT result = swapChain->GetBuffer(0, IID_PPV_ARGS(&backBuffer));
    if (FAILED(result)) {
        error = "Unable to access the Direct3D back buffer (" +
            HexError(static_cast<unsigned long>(result)) + ").";
        return false;
    }

    const HRESULT viewResult =
        device->CreateRenderTargetView(backBuffer, nullptr, &renderTarget);
    backBuffer->Release();
    if (FAILED(viewResult)) {
        error = "Unable to create the Direct3D render target (" +
            HexError(static_cast<unsigned long>(viewResult)) + ").";
        return false;
    }
    return true;
}

void Platform::Impl::DestroyRenderTarget() noexcept
{
    if (renderTarget != nullptr) {
        renderTarget->Release();
        renderTarget = nullptr;
    }
}

bool Platform::Impl::CreateDevice(std::string& error)
{
    DXGI_SWAP_CHAIN_DESC description{};
    description.BufferCount = 2;
    description.BufferDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    description.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
    description.OutputWindow = window;
    description.SampleDesc.Count = 1;
    description.Windowed = TRUE;
    description.SwapEffect = DXGI_SWAP_EFFECT_DISCARD;

    constexpr std::array featureLevels{
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
        D3D_FEATURE_LEVEL_10_0,
    };
    D3D_FEATURE_LEVEL selectedLevel{};
    HRESULT result = D3D11CreateDeviceAndSwapChain(nullptr,
        D3D_DRIVER_TYPE_HARDWARE, nullptr, 0, featureLevels.data(),
        static_cast<UINT>(featureLevels.size()), D3D11_SDK_VERSION,
        &description, &swapChain, &device, &selectedLevel, &deviceContext);

    if (FAILED(result)) {
        result = D3D11CreateDeviceAndSwapChain(nullptr, D3D_DRIVER_TYPE_WARP,
            nullptr, 0, featureLevels.data(),
            static_cast<UINT>(featureLevels.size()), D3D11_SDK_VERSION,
            &description, &swapChain, &device, &selectedLevel,
            &deviceContext);
    }
    if (FAILED(result)) {
        error = "Unable to initialize Direct3D 11 (" +
            HexError(static_cast<unsigned long>(result)) + ").";
        return false;
    }
    return CreateRenderTarget(error);
}

void Platform::Impl::DestroyDevice() noexcept
{
    DestroyRenderTarget();
    if (swapChain != nullptr) {
        swapChain->Release();
        swapChain = nullptr;
    }
    if (deviceContext != nullptr) {
        deviceContext->Release();
        deviceContext = nullptr;
    }
    if (device != nullptr) {
        device->Release();
        device = nullptr;
    }
}

void Platform::Impl::Shutdown() noexcept
{
    if (dx11BackendInitialized) {
        ImGui_ImplDX11_Shutdown();
        dx11BackendInitialized = false;
    }
    if (win32BackendInitialized) {
        ImGui_ImplWin32_Shutdown();
        win32BackendInitialized = false;
    }
    if (contextCreated) {
        ImGui::DestroyContext();
        contextCreated = false;
    }

    DestroyDevice();
    if (window != nullptr) {
        DestroyWindow(window);
        window = nullptr;
    }
    if (classRegistered) {
        UnregisterClassW(kWindowClassName, instance);
        classRegistered = false;
    }
    initialized = false;
}

LRESULT CALLBACK Platform::Impl::WindowProcedure(HWND window, UINT message,
    WPARAM wParam, LPARAM lParam)
{
    Impl* self = reinterpret_cast<Impl*>(GetWindowLongPtrW(
        window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        self = static_cast<Impl*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA,
            reinterpret_cast<LONG_PTR>(self));
        self->window = window;
    }

    if (ImGui::GetCurrentContext() != nullptr &&
        ImGui_ImplWin32_WndProcHandler(window, message, wParam, lParam)) {
        return 1;
    }

    switch (message) {
    case WM_SIZE:
        if (self != nullptr) {
            self->minimized = wParam == SIZE_MINIMIZED;
            if (!self->minimized) {
                self->pendingWidth = LOWORD(lParam);
                self->pendingHeight = HIWORD(lParam);
            }
        }
        return 0;
    case WM_DPICHANGED:
        if (self != nullptr) {
            self->dpiScale = static_cast<float>(HIWORD(wParam)) / 96.0f;
            const auto* suggested = reinterpret_cast<const RECT*>(lParam);
            SetWindowPos(window, nullptr, suggested->left, suggested->top,
                suggested->right - suggested->left,
                suggested->bottom - suggested->top,
                SWP_NOACTIVATE | SWP_NOZORDER);
        }
        return 0;
    case WM_GETMINMAXINFO:
        if (self != nullptr) {
            auto* info = reinterpret_cast<MINMAXINFO*>(lParam);
            info->ptMinTrackSize.x = static_cast<LONG>(
                static_cast<float>(kMinimumClientWidth) * self->dpiScale);
            info->ptMinTrackSize.y = static_cast<LONG>(
                static_cast<float>(kMinimumClientHeight) * self->dpiScale);
        }
        return 0;
    case WM_SYSCOMMAND:
        if ((wParam & 0xFFF0U) == SC_KEYMENU) {
            return 0;
        }
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_CLOSE:
        DestroyWindow(window);
        return 0;
    case WM_DESTROY:
        if (self != nullptr) {
            self->window = nullptr;
            self->quitRequested = true;
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

bool Platform::Initialize(std::wstring title, int width, int height,
    std::string& error)
{
    if (impl_->initialized) {
        return true;
    }

    ImGui_ImplWin32_EnableDpiAwareness();
    impl_->instance = GetModuleHandleW(nullptr);
    impl_->windowClass.cbSize = sizeof(impl_->windowClass);
    impl_->windowClass.style = CS_CLASSDC;
    impl_->windowClass.lpfnWndProc = &Impl::WindowProcedure;
    impl_->windowClass.hInstance = impl_->instance;
    impl_->windowClass.hIcon = LoadIconW(nullptr, IDI_APPLICATION);
    impl_->windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    impl_->windowClass.lpszClassName = kWindowClassName;
    impl_->windowClass.hIconSm = impl_->windowClass.hIcon;
    if (RegisterClassExW(&impl_->windowClass) == 0) {
        error = "Unable to register the application window (" +
            HexError(GetLastError()) + ").";
        return false;
    }
    impl_->classRegistered = true;

    RECT bounds{ 0, 0, width, height };
    AdjustWindowRect(&bounds, WS_OVERLAPPEDWINDOW, FALSE);
    impl_->window = CreateWindowExW(0, kWindowClassName, title.c_str(),
        WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
        bounds.right - bounds.left, bounds.bottom - bounds.top, nullptr,
        nullptr, impl_->instance, impl_.get());
    if (impl_->window == nullptr) {
        error = "Unable to create the application window (" +
            HexError(GetLastError()) + ").";
        impl_->Shutdown();
        return false;
    }

    const UINT dpi = GetDpiForWindow(impl_->window);
    impl_->dpiScale = dpi == 0 ? 1.0f : static_cast<float>(dpi) / 96.0f;
    EnableDarkTitleBar(impl_->window);

    if (!impl_->CreateDevice(error)) {
        impl_->Shutdown();
        return false;
    }

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    impl_->contextCreated = true;
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;
    ImGui::StyleColorsDark();

    if (!ImGui_ImplWin32_Init(impl_->window)) {
        error = "Unable to initialize the ImGui Win32 backend.";
        impl_->Shutdown();
        return false;
    }
    impl_->win32BackendInitialized = true;
    if (!ImGui_ImplDX11_Init(impl_->device, impl_->deviceContext)) {
        error = "Unable to initialize the ImGui Direct3D backend.";
        impl_->Shutdown();
        return false;
    }
    impl_->dx11BackendInitialized = true;

    ShowWindow(impl_->window, SW_SHOWDEFAULT);
    UpdateWindow(impl_->window);
    impl_->initialized = true;
    return true;
}

int Platform::Run(const std::function<void()>& drawFrame)
{
    if (!impl_->initialized || !drawFrame) {
        return 1;
    }

    MSG message{};
    while (!impl_->quitRequested) {
        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                impl_->quitRequested = true;
                break;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (impl_->quitRequested) {
            break;
        }
        if (impl_->minimized) {
            WaitMessage();
            continue;
        }

        if (impl_->pendingWidth != 0 && impl_->pendingHeight != 0) {
            impl_->DestroyRenderTarget();
            const HRESULT result = impl_->swapChain->ResizeBuffers(0,
                impl_->pendingWidth, impl_->pendingHeight,
                DXGI_FORMAT_UNKNOWN, 0);
            impl_->pendingWidth = 0;
            impl_->pendingHeight = 0;
            std::string resizeError;
            if (FAILED(result) || !impl_->CreateRenderTarget(resizeError)) {
                return 2;
            }
        }

        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ImGui::NewFrame();
        drawFrame();
        ImGui::Render();

        constexpr float clearColor[4] = {
            0.035f, 0.043f, 0.055f, 1.0f
        };
        impl_->deviceContext->OMSetRenderTargets(1, &impl_->renderTarget,
            nullptr);
        impl_->deviceContext->ClearRenderTargetView(impl_->renderTarget,
            clearColor);
        ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

        const HRESULT presentResult = impl_->swapChain->Present(1, 0);
        if (presentResult == DXGI_ERROR_DEVICE_REMOVED ||
            presentResult == DXGI_ERROR_DEVICE_RESET) {
            return 3;
        }
    }
    return static_cast<int>(message.wParam);
}

SaveDialogResult Platform::ShowSaveFileDialog(
    std::string_view suggestedFileName,
    std::filesystem::path& selectedPath, std::string& error) const
{
    std::wstring suggested = WideFromUtf8(suggestedFileName);
    if (suggested.empty()) {
        suggested = L"module_dump.bin";
    }
    suggested = std::filesystem::path(suggested).filename().wstring();

    std::vector<wchar_t> pathBuffer(32768, L'\0');
    const std::size_t copyLength =
        (std::min)(suggested.size(), pathBuffer.size() - 1);
    std::copy_n(suggested.data(), copyLength, pathBuffer.data());

    constexpr wchar_t filter[] =
        L"PE images and dumps\0*.dll;*.exe;*.sys;*.bin;*.dmp\0"
        L"All files\0*.*\0\0";
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = impl_->window;
    dialog.lpstrFilter = filter;
    dialog.lpstrFile = pathBuffer.data();
    dialog.nMaxFile = static_cast<DWORD>(pathBuffer.size());
    dialog.lpstrDefExt = L"bin";
    dialog.Flags = OFN_EXPLORER | OFN_NOCHANGEDIR | OFN_OVERWRITEPROMPT |
        OFN_PATHMUSTEXIST;

    if (GetSaveFileNameW(&dialog) != FALSE) {
        selectedPath = std::filesystem::path(pathBuffer.data());
        error.clear();
        return SaveDialogResult::Selected;
    }

    const DWORD dialogError = CommDlgExtendedError();
    if (dialogError == 0) {
        error.clear();
        return SaveDialogResult::Cancelled;
    }
    error = "The save dialog could not be opened (" +
        HexError(dialogError) + ").";
    return SaveDialogResult::Failed;
}

void Platform::RequestClose()
{
    if (impl_->window != nullptr) {
        PostMessageW(impl_->window, WM_CLOSE, 0, 0);
    }
}

bool Platform::IsForeground() const noexcept
{
    return impl_->window != nullptr && GetForegroundWindow() == impl_->window;
}

float Platform::DpiScale() const noexcept
{
    return impl_->dpiScale;
}

} // namespace dma_dumper
