#include "discord_rpc.h"
#include "cover_art.h"
#include "media_center.h"
#include "tray_icon.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <Shellapi.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <iostream>
#include <memory>
#include <optional>
#include <string>
#include <thread>

namespace {

constexpr wchar_t defaultClientId[] = L"1582784267132477572";
std::atomic_bool stopRequested = false;

BOOL WINAPI HandleConsoleControl(DWORD controlType) {
    if (controlType == CTRL_C_EVENT || controlType == CTRL_BREAK_EVENT || controlType == CTRL_CLOSE_EVENT) {
        stopRequested = true;
        return TRUE;
    }
    return FALSE;
}

std::wstring ReadClientIdFromEnvironment() {
    const DWORD size = GetEnvironmentVariableW(L"WMC2RPC_CLIENT_ID", nullptr, 0);
    if (size == 0) {
        return {};
    }

    std::wstring value(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"WMC2RPC_CLIENT_ID", value.data(), size);
    if (length == 0 || length >= size) {
        return {};
    }
    value.resize(length);
    return value;
}

void PrintUsage() {
    std::wcout << L"wmc2rpc - Windows Media Center Discord Rich Presence bridge\n"
                  L"Usage: wmc2rpc.exe [-console] [-debug-cover-images] [--client-id <Discord application ID>]\n\n"
                  L"Use -console to show diagnostic output. Defaults to application ID 1582784267132477572;\n"
                  L"Use -debug-cover-images to look up music cover art, send its HTTPS image URL to Discord,\n"
                  L"and save a Base64 debug copy under %LOCALAPPDATA%\\wmc2rpc\\debug-cover-images.\n"
                  L"This sends the current track title and artist to Apple's iTunes Search API.\n"
                  L"Override the application ID with --client-id or WMC2RPC_CLIENT_ID.\n";
}

bool EnableConsole() {
    if (!AttachConsole(ATTACH_PARENT_PROCESS) && GetLastError() != ERROR_ACCESS_DENIED && !AllocConsole()) {
        return false;
    }

    FILE* stream = nullptr;
    if (_wfreopen_s(&stream, L"CONIN$", L"r", stdin) != 0 ||
        _wfreopen_s(&stream, L"CONOUT$", L"w", stdout) != 0 ||
        _wfreopen_s(&stream, L"CONOUT$", L"w", stderr) != 0) {
        return false;
    }
    std::wcout.clear();
    std::wcerr.clear();
    return true;
}

bool IsNumericClientId(const std::wstring& value) {
    if (value.empty()) {
        return false;
    }
    for (const wchar_t character : value) {
        if (character < L'0' || character > L'9') {
            return false;
        }
    }
    return true;
}

bool SameActivityContent(const wmc2rpc::MediaCenterActivity& left,
                         const wmc2rpc::MediaCenterActivity& right) {
    return left.title == right.title && left.artist == right.artist && left.kind == right.kind &&
           left.status == right.status && left.durationSeconds == right.durationSeconds &&
           left.coverImageUrl == right.coverImageUrl;
}

const wchar_t* StatusName(wmc2rpc::PlaybackStatus status) {
    switch (status) {
    case wmc2rpc::PlaybackStatus::Playing: return L"Playing";
    case wmc2rpc::PlaybackStatus::Paused: return L"Paused";
    case wmc2rpc::PlaybackStatus::Recording: return L"Recording";
    case wmc2rpc::PlaybackStatus::Stopped: return L"Stopped";
    case wmc2rpc::PlaybackStatus::Idle: return L"Idle";
    }
    return L"Idle";
}

} // namespace

int WINAPI wWinMain(HINSTANCE, HINSTANCE, PWSTR, int) {
    int argc = 0;
    wchar_t** argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv == nullptr) {
        MessageBoxW(nullptr, L"Could not read the wmc2rpc command line.", L"wmc2rpc", MB_OK | MB_ICONERROR);
        return 1;
    }
    const std::unique_ptr<wchar_t*, decltype(&LocalFree)> arguments(argv, LocalFree);

    bool showConsole = false;
    std::atomic_bool debugCoverImages = false;
    for (int index = 1; index < argc; ++index) {
        const std::wstring argument = argv[index];
        if (argument == L"-console" || argument == L"-debug-cover-images") {
            showConsole = true;
        }
        if (argument == L"-debug-cover-images") {
            debugCoverImages = true;
        }
    }
    if (showConsole && !EnableConsole()) {
        MessageBoxW(nullptr, L"Could not open a console for diagnostic output.", L"wmc2rpc", MB_OK | MB_ICONERROR);
        return 1;
    }

    std::wstring clientId = ReadClientIdFromEnvironment();
    if (clientId.empty()) {
        clientId = defaultClientId;
    }
    for (int index = 1; index < argc; ++index) {
        const std::wstring argument = argv[index];
        if (argument == L"--help" || argument == L"-h") {
            PrintUsage();
            return 0;
        }
        if (argument == L"-console") {
            continue;
        }
        if (argument == L"-debug-cover-images") {
            debugCoverImages = true;
            continue;
        }
        if (argument == L"--client-id" && index + 1 < argc) {
            clientId = argv[++index];
            continue;
        }
        PrintUsage();
        std::wcerr << L"Unknown or incomplete argument: " << argument << L'\n';
        return 2;
    }

    if (!IsNumericClientId(clientId)) {
        PrintUsage();
        std::wcerr << L"Provide your Discord application's numeric ID using --client-id or WMC2RPC_CLIENT_ID.\n";
        return 2;
    }

    SetConsoleCtrlHandler(HandleConsoleControl, TRUE);
    std::wstring executablePath(32768, L'\0');
    const DWORD executableLength = GetModuleFileNameW(nullptr, executablePath.data(),
                                                       static_cast<DWORD>(executablePath.size()));
    if (executableLength == 0 || executableLength >= executablePath.size()) {
        std::wcerr << L"Could not determine the bridge executable path.\n";
        return 1;
    }
    executablePath.resize(executableLength);
    const std::size_t executableSeparator = executablePath.find_last_of(L"\\/");
    const std::wstring iconPath = (executableSeparator == std::wstring::npos
        ? std::wstring{}
        : executablePath.substr(0, executableSeparator + 1)) + L"wmc2rpc-icon.ico";

    wmc2rpc::TrayIcon trayIcon;
    if (!trayIcon.Initialize(iconPath, stopRequested, debugCoverImages)) {
        std::wcerr << L"Could not create the wmc2rpc notification-area icon.\n";
        return 1;
    }
    std::wcout << L"wmc2rpc is running in the notification area.\n";
    trayIcon.ShowNotification(
        L"wmc2rpc Notification Agent",
        L"wmc2rpc is running! Look for the wmc2rpc tray icon in your hidden icons menu.");

    wmc2rpc::DiscordRpc discord(wmc2rpc::NarrowClientId(clientId));
    std::optional<wmc2rpc::MediaCenterActivity> publishedActivity;
    std::optional<wmc2rpc::MediaCenterActivity> lastKnownMediaActivity;
    auto lastKnownMediaTime = std::chrono::steady_clock::time_point{};
    auto lastPresenceUpdate = std::chrono::steady_clock::time_point{};
    std::optional<long long> lastElapsedSample;
    std::wstring elapsedSampleTitle;
    auto lastElapsedProgress = std::chrono::steady_clock::time_point{};
    bool elapsedHasAdvanced = false;
    std::wstring coverLookupKey;
    std::wstring currentCoverImageUrl;
    std::optional<std::chrono::steady_clock::time_point> lastCoverLookupAttempt;

    while (!stopRequested) {
        auto activity = wmc2rpc::ReadMediaCenterAddInActivity();
        auto accessibleActivity = wmc2rpc::FindMediaCenterActivity();
        if (!activity) {
            activity = std::move(accessibleActivity);
        } else if (accessibleActivity) {
            if (activity->title == L"Windows Media Center") {
                activity->title = accessibleActivity->title;
            }
            if (activity->artist.empty()) {
                activity->artist = accessibleActivity->artist;
            }
            if (activity->kind == wmc2rpc::MediaKind::Video &&
                accessibleActivity->kind == wmc2rpc::MediaKind::Audio) {
                activity->kind = accessibleActivity->kind;
            }
            if (!activity->elapsedSeconds) {
                activity->elapsedSeconds = accessibleActivity->elapsedSeconds;
            }
            if (!activity->durationSeconds) {
                activity->durationSeconds = accessibleActivity->durationSeconds;
            }
            if (activity->status == wmc2rpc::PlaybackStatus::Idle &&
                accessibleActivity->status != wmc2rpc::PlaybackStatus::Idle) {
                activity->status = accessibleActivity->status;
            }
        }
        const auto now = std::chrono::steady_clock::now();
        bool retainedPreviousActivity = false;
        if (!activity && lastKnownMediaActivity &&
            wmc2rpc::IsLastKnownActivityRecent(
                *lastKnownMediaActivity,
                std::chrono::duration_cast<std::chrono::seconds>(now - lastKnownMediaTime))) {
            activity = lastKnownMediaActivity;
            retainedPreviousActivity = true;
        } else if (activity && lastKnownMediaActivity &&
                   wmc2rpc::ShouldRetainLastKnownActivity(
                       *activity, *lastKnownMediaActivity,
                       std::chrono::duration_cast<std::chrono::seconds>(now - lastKnownMediaTime))) {
            activity = lastKnownMediaActivity;
            retainedPreviousActivity = true;
        }

        if (activity) {
            if (debugCoverImages.load() && activity->kind == wmc2rpc::MediaKind::Audio && !activity->title.empty()) {
                const std::wstring lookupKey = activity->artist + L"\n" + activity->title;
                if (lookupKey != coverLookupKey) {
                    coverLookupKey = lookupKey;
                    currentCoverImageUrl.clear();
                    lastCoverLookupAttempt.reset();
                }
                if (currentCoverImageUrl.empty() &&
                    (!lastCoverLookupAttempt || now - *lastCoverLookupAttempt >= std::chrono::seconds(60))) {
                    lastCoverLookupAttempt = now;
                    currentCoverImageUrl = wmc2rpc::LookupMusicArtworkUrl(activity->title, activity->artist);
                    if (currentCoverImageUrl.empty()) {
                        std::wcerr << L"No matching public music cover image was found; will retry after 60 seconds.\n";
                    } else {
                        std::wstring base64Path;
                        if (wmc2rpc::SaveCoverImageAsBase64(currentCoverImageUrl, base64Path)) {
                            std::wcout << L"Cover image found; Base64 debug copy saved to " << base64Path << L"\n";
                        } else {
                            std::wcerr << L"Cover image URL found, but its Base64 debug copy could not be saved.\n";
                        }
                    }
                }
                activity->coverImageUrl = currentCoverImageUrl;
            } else {
                activity->coverImageUrl.clear();
            }

            if (activity->title != elapsedSampleTitle) {
                elapsedSampleTitle = activity->title;
                lastElapsedSample.reset();
                lastElapsedProgress = now;
                elapsedHasAdvanced = false;
            }
            if (activity->elapsedSeconds) {
                if (lastElapsedSample && *activity->elapsedSeconds > *lastElapsedSample) {
                    elapsedHasAdvanced = true;
                    lastElapsedProgress = now;
                    if (activity->status == wmc2rpc::PlaybackStatus::Idle) {
                        activity->status = wmc2rpc::PlaybackStatus::Playing;
                    }
                } else if (!lastElapsedSample || *activity->elapsedSeconds != *lastElapsedSample) {
                    lastElapsedProgress = now;
                } else if (elapsedHasAdvanced && activity->status == wmc2rpc::PlaybackStatus::Idle &&
                           now - lastElapsedProgress >= std::chrono::seconds(15)) {
                    activity->status = wmc2rpc::PlaybackStatus::Paused;
                }
                lastElapsedSample = activity->elapsedSeconds;
            }
            if (!retainedPreviousActivity && !wmc2rpc::IsGenericFallbackActivity(*activity)) {
                lastKnownMediaActivity = *activity;
                lastKnownMediaTime = now;
            }

            if (!discord.IsConnected() && discord.Connect()) {
                std::wcout << L"Connected to Discord.\n";
                publishedActivity.reset();
            }

            const bool contentChanged = !publishedActivity || !SameActivityContent(*activity, *publishedActivity);
            const bool elapsedChanged = publishedActivity && activity->elapsedSeconds != publishedActivity->elapsedSeconds;
            const bool playbackClockDue = elapsedChanged &&
                now - lastPresenceUpdate >= std::chrono::milliseconds(7500);
            if (discord.IsConnected() && (contentChanged || playbackClockDue)) {
                if (discord.SetActivity(*activity)) {
                    publishedActivity = *activity;
                    lastPresenceUpdate = now;
                    std::wcout << L"Presence updated: " << activity->title << L" ("
                               << StatusName(activity->status) << L")\n";
                } else {
                    publishedActivity.reset();
                    std::wcerr << L"Could not update Discord presence; will retry.\n";
                }
            }
        } else {
            if (publishedActivity) {
                if (discord.ClearActivity()) {
                    std::wcout << L"Windows Media Center closed; presence cleared.\n";
                }
                publishedActivity.reset();
            }
            lastElapsedSample.reset();
            elapsedSampleTitle.clear();
            elapsedHasAdvanced = false;
            lastKnownMediaActivity.reset();
        }

        for (int tenth = 0; tenth < 10 && !stopRequested; ++tenth) {
            trayIcon.PumpMessages();
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
        }
    }

    trayIcon.Shutdown();
    if (publishedActivity) {
        discord.ClearActivity();
    }
    SetConsoleCtrlHandler(HandleConsoleControl, FALSE);
    return 0;
}