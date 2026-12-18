#include "discord_rpc.h"

#define WIN32_LEAN_AND_MEAN
#include <Windows.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace wmc2rpc {
namespace {

constexpr unsigned int handshakeOpcode = 0;
constexpr unsigned int frameOpcode = 1;
constexpr unsigned int maximumPayloadSize = 1024 * 1024;

std::string ToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return {};
    }

    const int byteCount = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                              static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (byteCount <= 0) {
        return "Windows Media Center";
    }

    std::string result(static_cast<std::size_t>(byteCount), '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                        result.data(), byteCount, nullptr, nullptr);
    return result;
}

std::string EscapeJson(const std::string& value) {
    static constexpr char hex[] = "0123456789abcdef";
    std::string escaped;
    escaped.reserve(value.size());

    for (const unsigned char character : value) {
        switch (character) {
        case '"':
            escaped += "\\\"";
            break;
        case '\\':
            escaped += "\\\\";
            break;
        case '\b':
            escaped += "\\b";
            break;
        case '\f':
            escaped += "\\f";
            break;
        case '\n':
            escaped += "\\n";
            break;
        case '\r':
            escaped += "\\r";
            break;
        case '\t':
            escaped += "\\t";
            break;
        default:
            if (character < 0x20) {
                escaped += "\\u00";
                escaped += hex[(character >> 4) & 0x0f];
                escaped += hex[character & 0x0f];
            } else {
                escaped += static_cast<char>(character);
            }
        }
    }
    return escaped;
}

std::wstring TrimTitle(std::wstring title) {
    const auto first = title.find_first_not_of(L" \t\r\n");
    if (first == std::wstring::npos) {
        return {};
    }
    const auto last = title.find_last_not_of(L" \t\r\n");
    title = title.substr(first, last - first + 1);
    constexpr std::size_t maximumTitleLength = 110;
    if (title.size() > maximumTitleLength) {
        title.resize(maximumTitleLength);
        if (!title.empty() && title.back() >= 0xd800 && title.back() <= 0xdbff) {
            title.pop_back();
        }
    }
    return title;
}

std::wstring LimitField(std::wstring value) {
    constexpr std::size_t maximumFieldLength = 128;
    if (value.size() > maximumFieldLength) {
        value.resize(maximumFieldLength);
        if (!value.empty() && value.back() >= 0xd800 && value.back() <= 0xdbff) {
            value.pop_back();
        }
    }
    return value;
}

const wchar_t* StatusName(PlaybackStatus status) {
    switch (status) {
    case PlaybackStatus::Playing: return L"Playing";
    case PlaybackStatus::Paused: return L"Paused";
    case PlaybackStatus::Recording: return L"Recording";
    case PlaybackStatus::Stopped: return L"Stopped";
    case PlaybackStatus::Idle: return L"Idle";
    }
    return L"Idle";
}

const char* StatusAsset(PlaybackStatus status) {
    switch (status) {
    case PlaybackStatus::Playing: return "status_playing";
    case PlaybackStatus::Paused: return "status_paused";
    case PlaybackStatus::Recording: return "status_recording";
    case PlaybackStatus::Stopped: return "status_stopped";
    case PlaybackStatus::Idle: return "status_idle";
    }
    return "status_idle";
}

} // namespace

std::string NarrowClientId(const std::wstring& clientId) {
    return ToUtf8(clientId);
}

DiscordRpc::DiscordRpc(std::string clientId) : clientId_(std::move(clientId)) {}

DiscordRpc::~DiscordRpc() {
    Disconnect();
}

bool DiscordRpc::Connect() {
    if (IsConnected()) {
        return true;
    }

    for (int index = 0; index < 10; ++index) {
        const std::wstring pipeName = L"\\\\?\\pipe\\discord-ipc-" + std::to_wstring(index);
        WaitNamedPipeW(pipeName.c_str(), 100);
        HANDLE pipe = CreateFileW(pipeName.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                                  OPEN_EXISTING, 0, nullptr);
        if (pipe == INVALID_HANDLE_VALUE) {
            continue;
        }

        pipe_ = pipe;
        const std::string handshake = "{\"v\":1,\"client_id\":\"" + EscapeJson(clientId_) + "\"}";
        unsigned int responseOpcode = 0;
        std::string response;
        if (SendFrame(handshakeOpcode, handshake) && ReadFrame(responseOpcode, response, 2000) &&
            responseOpcode == frameOpcode && response.find("READY") != std::string::npos) {
            return true;
        }
        Disconnect();
    }
    return false;
}

bool DiscordRpc::IsConnected() {
    if (pipe_ == nullptr) {
        return false;
    }

    DWORD available = 0;
    if (!PeekNamedPipe(static_cast<HANDLE>(pipe_), nullptr, 0, nullptr, &available, nullptr)) {
        Disconnect();
        return false;
    }
    return true;
}

bool DiscordRpc::SetActivity(const MediaCenterActivity& activity) {
    if (!IsConnected()) {
        return false;
    }

    const std::wstring trimmedTitle = TrimTitle(activity.title);
    std::wstring details;
    unsigned int activityType = 3;
    if (activity.kind == MediaKind::Audio) {
        activityType = 2;
        details = trimmedTitle;
    } else if (activity.status == PlaybackStatus::Idle && trimmedTitle == L"Windows Media Center") {
        details = L"Windows Media Center";
    } else {
        details = L"Watching " + trimmedTitle;
    }

    const std::wstring state = activity.kind == MediaKind::Audio && !activity.artist.empty()
        ? TrimTitle(activity.artist)
        : StatusName(activity.status);

    const std::string detailsJson = EscapeJson(ToUtf8(LimitField(std::move(details))));
    const std::string stateJson = EscapeJson(ToUtf8(LimitField(std::move(state))));
    const std::string largeTextJson = EscapeJson(ToUtf8(LimitField(L"WMC: " + std::wstring(StatusName(activity.status)))));
    std::string timestampsJson;
    if (activity.kind == MediaKind::Audio && activity.status == PlaybackStatus::Playing &&
        activity.elapsedSeconds && activity.durationSeconds && *activity.elapsedSeconds >= 0 &&
        *activity.durationSeconds > 0) {
        const long long duration = *activity.durationSeconds;
        const long long elapsed = std::min(*activity.elapsedSeconds, duration);
        const long long currentTime = std::chrono::duration_cast<std::chrono::seconds>(
            std::chrono::system_clock::now().time_since_epoch()).count();
        const long long startTime = currentTime - elapsed;
        timestampsJson = ",\"timestamps\":{\"start\":" + std::to_string(startTime) +
                         ",\"end\":" + std::to_string(startTime + duration) + "}";
    }
    const std::string payload =
        "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
        ",\"activity\":{\"type\":" + std::to_string(activityType) +
        ",\"details\":\"" + detailsJson + "\",\"state\":\"" + stateJson + "\"" + timestampsJson +
        ",\"assets\":{\"large_image\":\"" +
        StatusAsset(activity.status) + "\",\"large_text\":\"" + largeTextJson +
        "\"}}},\"nonce\":\"" + std::to_string(++nonce_) + "\"}";

    if (SendFrame(frameOpcode, payload)) {
        return true;
    }
    Disconnect();
    return false;
}

bool DiscordRpc::ClearActivity() {
    if (!IsConnected()) {
        return false;
    }

    const std::string payload =
        "{\"cmd\":\"SET_ACTIVITY\",\"args\":{\"pid\":" + std::to_string(GetCurrentProcessId()) +
        ",\"activity\":null},\"nonce\":\"" + std::to_string(++nonce_) + "\"}";
    if (SendFrame(frameOpcode, payload)) {
        return true;
    }
    Disconnect();
    return false;
}

bool DiscordRpc::SendFrame(unsigned int opcode, const std::string& payload) {
    if (pipe_ == nullptr || payload.size() > maximumPayloadSize) {
        return false;
    }

    const std::uint32_t header[2] = {opcode, static_cast<std::uint32_t>(payload.size())};
    const auto writeAll = [this](const char* data, std::size_t length) {
        std::size_t offset = 0;
        while (offset < length) {
            DWORD written = 0;
            const DWORD remaining = static_cast<DWORD>(std::min<std::size_t>(length - offset, MAXDWORD));
            if (!WriteFile(static_cast<HANDLE>(pipe_), data + offset, remaining, &written, nullptr) || written == 0) {
                return false;
            }
            offset += written;
        }
        return true;
    };

    return writeAll(reinterpret_cast<const char*>(header), sizeof(header)) &&
           writeAll(payload.data(), payload.size());
}

bool DiscordRpc::ReadFrame(unsigned int& opcode, std::string& payload, unsigned int timeoutMs) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    std::uint32_t header[2]{};
    if (!ReadExact(reinterpret_cast<char*>(header), sizeof(header), deadline) || header[1] > maximumPayloadSize) {
        return false;
    }

    opcode = header[0];
    payload.assign(header[1], '\0');
    return header[1] == 0 || ReadExact(payload.data(), header[1], deadline);
}

bool DiscordRpc::ReadExact(char* data, unsigned int length, std::chrono::steady_clock::time_point deadline) {
    unsigned int offset = 0;
    while (offset < length && std::chrono::steady_clock::now() < deadline) {
        DWORD available = 0;
        if (!PeekNamedPipe(static_cast<HANDLE>(pipe_), nullptr, 0, nullptr, &available, nullptr)) {
            return false;
        }
        if (available == 0) {
            Sleep(10);
            continue;
        }

        const DWORD requested = std::min<DWORD>(available, length - offset);
        DWORD received = 0;
        if (!ReadFile(static_cast<HANDLE>(pipe_), data + offset, requested, &received, nullptr) || received == 0) {
            return false;
        }
        offset += received;
    }
    return offset == length;
}

void DiscordRpc::Disconnect() {
    if (pipe_ != nullptr) {
        CloseHandle(static_cast<HANDLE>(pipe_));
        pipe_ = nullptr;
    }
}

} // namespace wmc2rpc