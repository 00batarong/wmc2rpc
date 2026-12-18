#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include "media_center.h"

#include <iostream>
#include <string>
#include <thread>

namespace {

constexpr wchar_t pipeName[] = L"\\\\.\\pipe\\wmc2rpc-mediacenter";

bool CheckMessage(const std::string& message, bool expectActivity,
                  wmc2rpc::PlaybackStatus expectedStatus = wmc2rpc::PlaybackStatus::Idle) {
    HANDLE server = CreateNamedPipeW(pipeName, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE | PIPE_WAIT, 1,
                                     4096, 4096, 1000, nullptr);
    if (server == INVALID_HANDLE_VALUE) {
        std::cerr << "Could not create test pipe.\n";
        return false;
    }

    std::thread sender([server, &message]() {
        BOOL connected = ConnectNamedPipe(server, nullptr);
        if (!connected && GetLastError() != ERROR_PIPE_CONNECTED) {
            return;
        }
        DWORD written = 0;
        WriteFile(server, message.data(), static_cast<DWORD>(message.size()), &written, nullptr);
        FlushFileBuffers(server);
        DisconnectNamedPipe(server);
    });

    const auto activity = wmc2rpc::ReadMediaCenterAddInActivity();
    sender.join();
    CloseHandle(server);

    if (activity.has_value() != expectActivity) {
        std::cerr << "Unexpected parsed activity presence.\n";
        return false;
    }
    if (activity && activity->status != expectedStatus) {
        std::cerr << "Unexpected parsed playback status.\n";
        return false;
    }
    if (activity && (activity->title != L"What I Need" || activity->artist != L"Paper Skies" ||
                     activity->kind != wmc2rpc::MediaKind::Audio || activity->elapsedSeconds != 65 ||
                     activity->durationSeconds != 240)) {
        std::cerr << "Parsed activity fields did not match the test message.\n";
        return false;
    }
    return true;
}

} // namespace

int main() {
    if (!CheckMessage("playing\taudio\t65\t240\tWhat I Need\tPaper Skies\n", true,
                      wmc2rpc::PlaybackStatus::Playing) ||
        !CheckMessage("none\tvideo\t\t\t\t\n", false) ||
        !CheckMessage("playing\taudio\tinvalid\t240\tWhat I Need\tPaper Skies\n", false) ||
        !CheckMessage("unknown\taudio\t65\t240\tWhat I Need\tPaper Skies\n", false) ||
        !CheckMessage("playing\taudio\t65\t240\tWhat I Need\tPaper Skies\tExtra\n", false)) {
        return 1;
    }
    std::cout << "Media Center add-in protocol tests passed.\n";
    return 0;
}