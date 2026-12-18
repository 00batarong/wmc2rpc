#include "tray_icon.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <Shellapi.h>

#include <algorithm>
#include <cwchar>
#include <filesystem>
#include <iterator>
#include <string>
#include <vector>

namespace wmc2rpc {
namespace {

constexpr UINT trayCallbackMessage = WM_APP + 1;
constexpr UINT openMediaCenterCommand = 1001;
constexpr UINT openMediaCenterWithoutAddInCommand = 1002;
constexpr UINT closeBridgeCommand = 1003;
constexpr UINT debugCoverImagesCommand = 1004;
constexpr wchar_t windowClassName[] = L"wmc2rpc.TrayWindow";

std::wstring FindMediaCenterExecutable() {
    std::vector<std::wstring> candidates;

    std::wstring windowsDirectory(32768, L'\0');
    const UINT windowsLength = GetWindowsDirectoryW(windowsDirectory.data(),
                                                     static_cast<UINT>(windowsDirectory.size()));
    if (windowsLength > 0 && windowsLength < windowsDirectory.size()) {
        windowsDirectory.resize(windowsLength);
        candidates.push_back(windowsDirectory + L"\\ehome\\ehshell.exe");
    }

    const DWORD programFilesLength = GetEnvironmentVariableW(L"ProgramFiles(x86)", nullptr, 0);
    if (programFilesLength > 1) {
        std::wstring programFiles(programFilesLength, L'\0');
        const DWORD length = GetEnvironmentVariableW(L"ProgramFiles(x86)", programFiles.data(), programFilesLength);
        if (length > 0 && length < programFilesLength) {
            programFiles.resize(length);
            candidates.push_back(programFiles + L"\\ehome\\ehshell.exe");
        }
    }

    for (const std::wstring& candidate : candidates) {
        if (std::filesystem::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}

std::vector<wchar_t> BuildDisabledAddInEnvironment() {
    std::vector<std::wstring> entries;
    LPWCH environment = GetEnvironmentStringsW();
    if (environment == nullptr) {
        return {};
    }

    for (const wchar_t* entry = environment; *entry != L'\0'; entry += std::wcslen(entry) + 1) {
        const std::wstring value(entry);
        const std::size_t separator = value.find(L'=');
        if (separator != std::wstring::npos &&
            _wcsicmp(value.substr(0, separator).c_str(), L"WMC2RPC_DISABLE_ADDIN") == 0) {
            continue;
        }
        entries.push_back(value);
    }
    FreeEnvironmentStringsW(environment);

    entries.emplace_back(L"WMC2RPC_DISABLE_ADDIN=1");
    std::sort(entries.begin(), entries.end(), [](const std::wstring& left, const std::wstring& right) {
        return _wcsicmp(left.c_str(), right.c_str()) < 0;
    });

    std::vector<wchar_t> block;
    for (const std::wstring& entry : entries) {
        block.insert(block.end(), entry.begin(), entry.end());
        block.push_back(L'\0');
    }
    block.push_back(L'\0');
    return block;
}

} // namespace

TrayIcon::~TrayIcon() {
    Shutdown();
}

bool TrayIcon::Initialize(const std::wstring& iconPath, std::atomic_bool& stopRequested,
                          std::atomic_bool& debugCoverImages) {
    stopRequested_ = &stopRequested;
    debugCoverImages_ = &debugCoverImages;

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProcedure;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = windowClassName;
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
        return false;
    }

    window_ = CreateWindowExW(0, windowClassName, L"wmc2rpc", 0, 0, 0, 0, 0,
                              nullptr, nullptr, windowClass.hInstance, this);
    if (window_ == nullptr) {
        return false;
    }

    icon_ = static_cast<HICON>(LoadImageW(nullptr, iconPath.c_str(), IMAGE_ICON, 0, 0,
                                          LR_LOADFROMFILE | LR_DEFAULTSIZE));
    ownsIcon_ = icon_ != nullptr;
    if (icon_ == nullptr) {
        icon_ = LoadIconW(nullptr, MAKEINTRESOURCEW(32512));
    }

    notification_.cbSize = sizeof(notification_);
    notification_.hWnd = window_;
    notification_.uID = 1;
    notification_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    notification_.uCallbackMessage = trayCallbackMessage;
    notification_.hIcon = icon_;
    lstrcpynW(notification_.szTip, L"wmc2rpc - Discord Rich Presence",
               static_cast<int>(std::size(notification_.szTip)));
    if (!Shell_NotifyIconW(NIM_ADD, &notification_)) {
        Shutdown();
        return false;
    }
    added_ = true;
    notification_.uVersion = NOTIFYICON_VERSION_4;
    Shell_NotifyIconW(NIM_SETVERSION, &notification_);
    return true;
}

void TrayIcon::ShowNotification(const std::wstring& title, const std::wstring& message) {
    if (!added_) {
        return;
    }

    notification_.uFlags = NIF_INFO;
    notification_.dwInfoFlags = NIIF_INFO;
    notification_.uTimeout = 10000;
    lstrcpynW(notification_.szInfoTitle, title.c_str(), static_cast<int>(std::size(notification_.szInfoTitle)));
    lstrcpynW(notification_.szInfo, message.c_str(), static_cast<int>(std::size(notification_.szInfo)));
    Shell_NotifyIconW(NIM_MODIFY, &notification_);
    notification_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
}

void TrayIcon::PumpMessages() {
    MSG message{};
    while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
        TranslateMessage(&message);
        DispatchMessageW(&message);
    }
}

void TrayIcon::Shutdown() {
    if (added_) {
        Shell_NotifyIconW(NIM_DELETE, &notification_);
        added_ = false;
    }
    if (window_ != nullptr) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    if (icon_ != nullptr && ownsIcon_) {
        DestroyIcon(icon_);
    }
    icon_ = nullptr;
    ownsIcon_ = false;
}

LRESULT CALLBACK TrayIcon::WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    auto* trayIcon = reinterpret_cast<TrayIcon*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        trayIcon = static_cast<TrayIcon*>(create->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(trayIcon));
    }

    if (trayIcon == nullptr) {
        return DefWindowProcW(window, message, wParam, lParam);
    }

    if (message == trayCallbackMessage) {
        const UINT event = LOWORD(lParam);
        if (event == WM_RBUTTONUP || event == WM_CONTEXTMENU) {
            trayIcon->ShowContextMenu();
        } else if (event == WM_LBUTTONDBLCLK) {
            trayIcon->LaunchMediaCenter(false);
        }
        return 0;
    }
    if (message == WM_DESTROY) {
        return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
}

void TrayIcon::ShowContextMenu() {
    HMENU menu = CreatePopupMenu();
    if (menu == nullptr) {
        return;
    }

    AppendMenuW(menu, MF_STRING, openMediaCenterCommand, L"Open Media Center");
    AppendMenuW(menu, MF_STRING, openMediaCenterWithoutAddInCommand, L"Open Media Center without plugin");
    const UINT debugCoverImagesFlags = MF_STRING |
        (debugCoverImages_ != nullptr && debugCoverImages_->load() ? MF_CHECKED : MF_UNCHECKED);
    AppendMenuW(menu, debugCoverImagesFlags, debugCoverImagesCommand, L"Debug Cover Images");
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, closeBridgeCommand, L"Close wmc2rpc");

    POINT cursor{};
    GetCursorPos(&cursor);
    SetForegroundWindow(window_);
    const UINT command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                        cursor.x, cursor.y, 0, window_, nullptr);
    PostMessageW(window_, WM_NULL, 0, 0);
    DestroyMenu(menu);

    if (command == openMediaCenterCommand) {
        LaunchMediaCenter(false);
    } else if (command == openMediaCenterWithoutAddInCommand) {
        LaunchMediaCenter(true);
    } else if (command == debugCoverImagesCommand && debugCoverImages_ != nullptr) {
        debugCoverImages_->store(!debugCoverImages_->load());
    } else if (command == closeBridgeCommand && stopRequested_ != nullptr) {
        *stopRequested_ = true;
    }
}

void TrayIcon::LaunchMediaCenter(bool disableAddIn) {
    const std::wstring executable = FindMediaCenterExecutable();
    if (executable.empty()) {
        MessageBoxW(window_, L"Windows Media Center (ehome) was not found in the standard locations.",
                    L"wmc2rpc", MB_OK | MB_ICONWARNING);
        return;
    }

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    std::vector<wchar_t> environment;
    LPVOID environmentBlock = nullptr;
    DWORD creationFlags = 0;
    if (disableAddIn) {
        environment = BuildDisabledAddInEnvironment();
        if (environment.empty()) {
            MessageBoxW(window_, L"Could not prepare the no-plugin launch environment.",
                        L"wmc2rpc", MB_OK | MB_ICONERROR);
            return;
        }
        environmentBlock = environment.data();
        creationFlags = CREATE_UNICODE_ENVIRONMENT;
    }

    std::wstring executableCommand = L"\"" + executable + L"\"";
    const std::wstring workingDirectory = std::filesystem::path(executable).parent_path().wstring();
    if (!CreateProcessW(executable.c_str(), executableCommand.data(), nullptr, nullptr, FALSE,
                        creationFlags, environmentBlock, workingDirectory.c_str(), &startup, &process)) {
        MessageBoxW(window_, L"Windows Media Center could not be started.",
                    L"wmc2rpc", MB_OK | MB_ICONERROR);
        return;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
}

} // namespace wmc2rpc