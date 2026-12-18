#pragma once

#include <Windows.h>
#include <Shellapi.h>

#include <atomic>
#include <string>

namespace wmc2rpc {

class TrayIcon {
public:
    TrayIcon() = default;
    ~TrayIcon();

    TrayIcon(const TrayIcon&) = delete;
    TrayIcon& operator=(const TrayIcon&) = delete;

    bool Initialize(const std::wstring& iconPath, std::atomic_bool& stopRequested,
                   std::atomic_bool& debugCoverImages);
    void ShowNotification(const std::wstring& title, const std::wstring& message);
    void PumpMessages();
    void Shutdown();

private:
    static LRESULT CALLBACK WindowProcedure(HWND window, UINT message, WPARAM wParam, LPARAM lParam);
    void ShowContextMenu();
    void LaunchMediaCenter(bool disableAddIn);

    HWND window_ = nullptr;
    HICON icon_ = nullptr;
    NOTIFYICONDATAW notification_{};
    std::atomic_bool* stopRequested_ = nullptr;
    std::atomic_bool* debugCoverImages_ = nullptr;
    bool added_ = false;
    bool ownsIcon_ = false;
};

} // namespace wmc2rpc