#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <UIAutomation.h>
#include <oleauto.h>

#include "media_center.h"

#include <algorithm>
#include <chrono>
#include <cwctype>
#include <regex>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace wmc2rpc {
namespace {

constexpr CLSID uiAutomationClassId{
    0xff48dba4, 0x60ef, 0x4201, {0xaa, 0x87, 0x54, 0x10, 0x3e, 0xef, 0x59, 0x4e}};

struct WindowSearch {
    std::wstring title;
    HWND window = nullptr;
};

struct AccessibleText {
    std::wstring name;
    std::wstring value;
};

bool IsIgnoredWindowName(const std::wstring& name) {
    return _wcsicmp(name.c_str(), L"D3DProxyWindow") == 0 ||
           _wcsicmp(name.c_str(), L"ms_sqlce_se_notify_wndproc") == 0;
}

BOOL CALLBACK FindMediaCenterWindow(HWND window, LPARAM parameter) {
    if (!IsWindowVisible(window) || GetWindow(window, GW_OWNER) != nullptr) {
        return TRUE;
    }

    wchar_t className[256]{};
    const int classNameLength = GetClassNameW(window, className, sizeof(className) / sizeof(className[0]));
    if (classNameLength > 0 && IsIgnoredWindowName(className)) {
        return TRUE;
    }

    DWORD processId = 0;
    GetWindowThreadProcessId(window, &processId);
    if (processId == 0) {
        return TRUE;
    }

    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, processId);
    if (process == nullptr) {
        return TRUE;
    }

    std::vector<wchar_t> path(32768);
    DWORD pathLength = static_cast<DWORD>(path.size());
    const BOOL gotPath = QueryFullProcessImageNameW(process, 0, path.data(), &pathLength);
    CloseHandle(process);
    if (!gotPath) {
        return TRUE;
    }

    const std::wstring executable(path.data(), pathLength);
    const std::size_t separator = executable.find_last_of(L"\\/");
    const std::wstring filename = executable.substr(separator == std::wstring::npos ? 0 : separator + 1);
    if (_wcsicmp(filename.c_str(), L"ehshell.exe") != 0) {
        return TRUE;
    }

    const int titleLength = GetWindowTextLengthW(window);
    if (titleLength <= 0) {
        return TRUE;
    }

    std::wstring title(static_cast<std::size_t>(titleLength) + 1, L'\0');
    const int copiedLength = GetWindowTextW(window, title.data(), titleLength + 1);
    if (copiedLength <= 0) {
        return TRUE;
    }
    title.resize(static_cast<std::size_t>(copiedLength));
    if (IsIgnoredWindowName(title)) {
        return TRUE;
    }

    auto* search = reinterpret_cast<WindowSearch*>(parameter);
    search->title = std::move(title);
    search->window = window;
    return FALSE;
}

std::wstring Lowercase(std::wstring value) {
    std::transform(value.begin(), value.end(), value.begin(), [](wchar_t character) {
        return static_cast<wchar_t>(std::towlower(character));
    });
    return value;
}

std::wstring Trim(std::wstring value) {
    const auto first = value.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) {
        return {};
    }
    const auto last = value.find_last_not_of(L" \t\r\n");
    return value.substr(first, last - first + 1);
}

bool ContainsWord(const std::wstring& value, const std::wstring& word) {
    std::size_t position = value.find(word);
    while (position != std::wstring::npos) {
        const std::size_t end = position + word.size();
        const bool leftBoundary = position == 0 || !std::iswalnum(value[position - 1]);
        const bool rightBoundary = end == value.size() || !std::iswalnum(value[end]);
        if (leftBoundary && rightBoundary) {
            return true;
        }
        position = value.find(word, position + 1);
    }
    return false;
}

std::wstring VariantString(const VARIANT& value) {
    if (value.vt != VT_BSTR || value.bstrVal == nullptr) {
        return {};
    }
    return std::wstring(value.bstrVal, SysStringLen(value.bstrVal));
}

std::vector<AccessibleText> ReadAccessibleText(HWND window) {
    std::vector<AccessibleText> result;
    const HRESULT initialization = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
    const bool uninitialize = SUCCEEDED(initialization);
    if (FAILED(initialization) && initialization != RPC_E_CHANGED_MODE) {
        return result;
    }

    IUIAutomation* automation = nullptr;
    IUIAutomationElement* root = nullptr;
    IUIAutomationCondition* condition = nullptr;
    IUIAutomationElementArray* elements = nullptr;

    if (SUCCEEDED(CoCreateInstance(uiAutomationClassId, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(&automation))) &&
        SUCCEEDED(automation->ElementFromHandle(window, &root)) &&
        SUCCEEDED(automation->CreateTrueCondition(&condition)) &&
        SUCCEEDED(root->FindAll(TreeScope_Descendants, condition, &elements))) {
        int length = 0;
        if (SUCCEEDED(elements->get_Length(&length))) {
            const int count = std::min(length, 512);
            result.reserve(static_cast<std::size_t>(count));
            for (int index = 0; index < count; ++index) {
                IUIAutomationElement* element = nullptr;
                if (FAILED(elements->GetElement(index, &element))) {
                    continue;
                }

                AccessibleText text;
                VARIANT property;
                VariantInit(&property);
                if (SUCCEEDED(element->GetCurrentPropertyValue(UIA_NamePropertyId, &property))) {
                    text.name = VariantString(property);
                }
                VariantClear(&property);

                VariantInit(&property);
                if (SUCCEEDED(element->GetCurrentPropertyValue(UIA_ValueValuePropertyId, &property))) {
                    text.value = VariantString(property);
                }
                VariantClear(&property);

                if (!text.name.empty() || !text.value.empty()) {
                    result.push_back(std::move(text));
                }
                element->Release();
            }
        }
    }

    if (elements != nullptr) elements->Release();
    if (condition != nullptr) condition->Release();
    if (root != nullptr) root->Release();
    if (automation != nullptr) automation->Release();
    if (uninitialize) CoUninitialize();
    return result;
}

bool IsLabel(const std::wstring& value, const std::wstring& label) {
    const std::wstring normalized = Lowercase(Trim(value));
    return normalized == Lowercase(label) ||
           (normalized.size() > label.size() && normalized.compare(0, label.size(), Lowercase(label)) == 0 &&
            normalized[label.size()] == L':');
}

std::wstring ValueAfterColon(const std::wstring& value) {
    const auto separator = value.find(L':');
    return separator == std::wstring::npos ? std::wstring{} : Trim(value.substr(separator + 1));
}

std::optional<long long> ParseClock(const std::wstring& value) {
    std::vector<long long> parts;
    std::wistringstream input(value);
    std::wstring part;
    while (std::getline(input, part, L':')) {
        if (part.empty() || !std::all_of(part.begin(), part.end(), [](wchar_t character) {
                return character >= L'0' && character <= L'9';
            })) {
            return std::nullopt;
        }
        try {
            parts.push_back(std::stoll(part));
        } catch (...) {
            return std::nullopt;
        }
    }

    if (parts.size() == 2 && parts[1] < 60) {
        return parts[0] * 60 + parts[1];
    }
    if (parts.size() == 3 && parts[1] < 60 && parts[2] < 60) {
        return parts[0] * 3600 + parts[1] * 60 + parts[2];
    }
    return std::nullopt;
}

std::optional<std::pair<long long, long long>> ParseTimePair(const std::wstring& value) {
    static const std::wregex pattern(
        L"((?:[0-9]{1,3}:)?[0-9]{1,3}:[0-9]{2})\\s*(?:elapsed\\s*)?(?:/|out\\s+of|of)\\s*"
        L"((?:[0-9]{1,3}:)?[0-9]{1,3}:[0-9]{2})",
        std::regex_constants::icase);
    std::wsmatch match;
    if (!std::regex_search(value, match, pattern)) {
        return std::nullopt;
    }
    const auto elapsed = ParseClock(match[1].str());
    const auto duration = ParseClock(match[2].str());
    if (!elapsed || !duration || *elapsed > *duration) {
        return std::nullopt;
    }
    return std::pair{*elapsed, *duration};
}

PlaybackStatus DetectStatus(const std::wstring& windowTitle, const std::vector<AccessibleText>& texts) {
    const auto explicitStatus = [](const std::wstring& name, const std::wstring& value,
                                   const std::wstring& status) {
        const std::wstring lowerName = Lowercase(Trim(name));
        const std::wstring lowerValue = Lowercase(Trim(value));
        const std::wstring lowerStatus = Lowercase(status);
        return lowerName == lowerStatus || lowerValue == lowerStatus ||
               ((lowerName.find(L"status") != std::wstring::npos ||
                 lowerName.find(L"playback") != std::wstring::npos) &&
                (ContainsWord(lowerName, lowerStatus) || ContainsWord(lowerValue, lowerStatus)));
    };
    const auto isAction = [](const std::wstring& name, const std::wstring& value,
                             const std::wstring& action) {
        const std::wstring lowerAction = Lowercase(action);
        return ContainsWord(Lowercase(Trim(name)), lowerAction) ||
               ContainsWord(Lowercase(Trim(value)), lowerAction);
    };

    for (const auto& text : texts) {
        if (explicitStatus(text.name, text.value, L"recording") ||
            isAction(text.name, text.value, L"stop recording")) {
            return PlaybackStatus::Recording;
        }
    }
    for (const auto& text : texts) {
        if (explicitStatus(text.name, text.value, L"paused") ||
            isAction(text.name, text.value, L"resume") ||
            isAction(text.name, text.value, L"resume playback")) {
            return PlaybackStatus::Paused;
        }
    }
    for (const auto& text : texts) {
        if (explicitStatus(text.name, text.value, L"playing") ||
            isAction(text.name, text.value, L"pause") ||
            isAction(text.name, text.value, L"pause playback") ||
            IsLabel(text.name, L"now playing")) {
            return PlaybackStatus::Playing;
        }
        if (explicitStatus(text.name, text.value, L"stopped")) {
            return PlaybackStatus::Stopped;
        }
    }

    const std::wstring caption = Lowercase(windowTitle);
    if (caption.find(L"recording") != std::wstring::npos) return PlaybackStatus::Recording;
    if (caption.find(L"paused") != std::wstring::npos) return PlaybackStatus::Paused;
    if (caption.find(L"playing:") != std::wstring::npos || caption.find(L"now playing") != std::wstring::npos) {
        return PlaybackStatus::Playing;
    }
    if (caption.find(L"stopped") != std::wstring::npos) return PlaybackStatus::Stopped;
    return PlaybackStatus::Idle;
}

std::wstring CleanWindowTitle(std::wstring title) {
    title = Trim(std::move(title));
    for (const std::wstring suffix : {L" - Windows Media Center", L" | Windows Media Center"}) {
        if (title.size() >= suffix.size() &&
            Lowercase(title.substr(title.size() - suffix.size())) == Lowercase(suffix)) {
            title = Trim(title.substr(0, title.size() - suffix.size()));
        }
    }
    return title.empty() ? L"Windows Media Center" : title;
}

std::optional<std::string> ReadAddInMessage() {
    constexpr wchar_t pipeName[] = L"\\\\.\\pipe\\wmc2rpc-mediacenter";
    if (!WaitNamedPipeW(pipeName, 100)) {
        return std::nullopt;
    }

    HANDLE pipe = CreateFileW(pipeName, GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
    if (pipe == INVALID_HANDLE_VALUE) {
        return std::nullopt;
    }

    std::string message;
    bool complete = false;
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
    while (message.size() < 16384 && std::chrono::steady_clock::now() < deadline) {
        DWORD available = 0;
        if (!PeekNamedPipe(pipe, nullptr, 0, nullptr, &available, nullptr)) {
            break;
        }
        if (available == 0) {
            Sleep(10);
            continue;
        }

        char character = '\0';
        DWORD received = 0;
        if (!ReadFile(pipe, &character, 1, &received, nullptr) || received == 0) {
            break;
        }
        if (character == '\n') {
            complete = true;
            break;
        }
        if (character != '\r') {
            message.push_back(character);
        }
    }
    CloseHandle(pipe);
    if (!complete) {
        return std::nullopt;
    }
    return message;
}

std::optional<std::wstring> Utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return std::wstring{};
    }
    const int characterCount = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                                   static_cast<int>(value.size()), nullptr, 0);
    if (characterCount <= 0) {
        return std::nullopt;
    }
    std::wstring result(static_cast<std::size_t>(characterCount), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                            result.data(), characterCount) != characterCount) {
        return std::nullopt;
    }
    return result;
}

bool ParseOptionalSeconds(const std::string& value, std::optional<long long>& result) {
    if (value.empty()) {
        result.reset();
        return true;
    }
    if (!std::all_of(value.begin(), value.end(), [](unsigned char character) {
            return character >= '0' && character <= '9';
        })) {
        return false;
    }
    try {
        const long long seconds = std::stoll(value);
        if (seconds < 0) {
            return false;
        }
        result = seconds;
        return true;
    } catch (...) {
        return false;
    }
}

std::optional<MediaCenterActivity> ParseAddInMessage(const std::string& message) {
    std::vector<std::string> fields;
    std::size_t start = 0;
    for (int field = 0; field < 5; ++field) {
        const std::size_t separator = message.find('\t', start);
        if (separator == std::string::npos) {
            return std::nullopt;
        }
        fields.push_back(message.substr(start, separator - start));
        start = separator + 1;
    }
    if (message.find('\t', start) != std::string::npos) {
        return std::nullopt;
    }
    fields.push_back(message.substr(start));

    if (fields[0] == "none") {
        return std::nullopt;
    }

    MediaCenterActivity activity;
    if (fields[0] == "playing") {
        activity.status = PlaybackStatus::Playing;
    } else if (fields[0] == "paused") {
        activity.status = PlaybackStatus::Paused;
    } else if (fields[0] == "stopped") {
        activity.status = PlaybackStatus::Stopped;
    } else if (fields[0] == "recording") {
        activity.status = PlaybackStatus::Recording;
    } else if (fields[0] == "idle") {
        activity.status = PlaybackStatus::Idle;
    } else {
        return std::nullopt;
    }

    if (fields[1] == "audio") {
        activity.kind = MediaKind::Audio;
    } else if (fields[1] != "video") {
        return std::nullopt;
    }
    if (!ParseOptionalSeconds(fields[2], activity.elapsedSeconds) ||
        !ParseOptionalSeconds(fields[3], activity.durationSeconds)) {
        return std::nullopt;
    }

    const auto title = Utf8ToWide(fields[4]);
    const auto artist = Utf8ToWide(fields[5]);
    if (!title || !artist) {
        return std::nullopt;
    }
    activity.title = title->empty() ? L"Windows Media Center" : *title;
    activity.artist = *artist;
    if (activity.elapsedSeconds && activity.durationSeconds &&
        *activity.elapsedSeconds > *activity.durationSeconds) {
        activity.elapsedSeconds.reset();
    }
    return activity;
}

} // namespace

std::optional<MediaCenterActivity> FindMediaCenterActivity() {
    WindowSearch search;
    EnumWindows(FindMediaCenterWindow, reinterpret_cast<LPARAM>(&search));
    if (search.window == nullptr || search.title.empty()) {
        return std::nullopt;
    }

    MediaCenterActivity activity;
    activity.title = CleanWindowTitle(search.title);
    const std::vector<AccessibleText> texts = ReadAccessibleText(search.window);
    bool hasArtistLabel = false;
    bool hasMusicLabel = false;
    for (const auto& text : texts) {
        const std::wstring name = Lowercase(Trim(text.name));
        const std::wstring value = Trim(text.value);
        if (IsLabel(text.name, L"title") || IsLabel(text.name, L"track") ||
            IsLabel(text.name, L"now playing")) {
            const std::wstring candidate = value.empty() ? ValueAfterColon(text.name) : value;
            if (!candidate.empty()) activity.title = candidate;
        }
        if (IsLabel(text.name, L"artist")) {
            const std::wstring candidate = value.empty() ? ValueAfterColon(text.name) : value;
            if (!candidate.empty()) activity.artist = candidate;
            hasArtistLabel = true;
        }
        hasMusicLabel = hasMusicLabel || IsLabel(text.name, L"album") || IsLabel(text.name, L"song") ||
                        (IsLabel(text.name, L"type") &&
                         (Lowercase(value) == L"music" || Lowercase(value) == L"audio"));

        if (const auto pair = ParseTimePair(text.name + L" " + text.value)) {
            activity.elapsedSeconds = pair->first;
            activity.durationSeconds = pair->second;
        }

        const std::wstring lowerName = Lowercase(text.name);
        if (lowerName.find(L"position") != std::wstring::npos || lowerName.find(L"elapsed") != std::wstring::npos ||
            lowerName.find(L"current time") != std::wstring::npos) {
            if (const auto elapsed = ParseClock(value)) activity.elapsedSeconds = elapsed;
        }
        if (lowerName.find(L"duration") != std::wstring::npos || lowerName.find(L"length") != std::wstring::npos ||
            lowerName.find(L"total time") != std::wstring::npos) {
            if (const auto duration = ParseClock(value)) activity.durationSeconds = duration;
        }
    }

    if (activity.artist.empty()) {
        const auto by = activity.title.find(L" by ");
        if (by != std::wstring::npos && by > 0 && by + 4 < activity.title.size()) {
            activity.artist = Trim(activity.title.substr(by + 4));
            activity.title = Trim(activity.title.substr(0, by));
            hasArtistLabel = true;
        }
    }
    activity.kind = hasArtistLabel || hasMusicLabel ? MediaKind::Audio : MediaKind::Video;
    activity.status = DetectStatus(search.title, texts);
    if (activity.elapsedSeconds && activity.durationSeconds &&
        *activity.elapsedSeconds > *activity.durationSeconds) {
        activity.elapsedSeconds.reset();
    }
    return activity;
}

std::optional<MediaCenterActivity> ReadMediaCenterAddInActivity() {
    const auto message = ReadAddInMessage();
    return message ? ParseAddInMessage(*message) : std::nullopt;
}

bool IsGenericFallbackActivity(const MediaCenterActivity& activity) {
    return activity.title == L"Windows Media Center" && activity.artist.empty() &&
           activity.kind == MediaKind::Video;
}

bool IsLastKnownActivityRecent(const MediaCenterActivity& lastKnown,
                               std::chrono::seconds fallbackDuration) {
    constexpr auto retentionWindow = std::chrono::seconds(15);
    return fallbackDuration < retentionWindow && !IsGenericFallbackActivity(lastKnown);
}

bool ShouldRetainLastKnownActivity(const MediaCenterActivity& observed,
                                   const MediaCenterActivity& lastKnown,
                                   std::chrono::seconds fallbackDuration) {
    return IsGenericFallbackActivity(observed) &&
           IsLastKnownActivityRecent(lastKnown, fallbackDuration);
}

} // namespace wmc2rpc