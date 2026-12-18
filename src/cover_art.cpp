#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#include <Winhttp.h>

#include "cover_art.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>
#include <utility>
#include <vector>

namespace wmc2rpc {
namespace {

constexpr std::size_t maximumResponseSize = 1024 * 1024;
constexpr std::size_t maximumCoverImageSize = 2 * 1024 * 1024;
constexpr wchar_t itunesHost[] = L"itunes.apple.com";

class InternetHandle {
public:
    explicit InternetHandle(HINTERNET handle = nullptr) : handle_(handle) {}
    ~InternetHandle() {
        if (handle_ != nullptr) {
            WinHttpCloseHandle(handle_);
        }
    }

    InternetHandle(const InternetHandle&) = delete;
    InternetHandle& operator=(const InternetHandle&) = delete;

    HINTERNET Get() const { return handle_; }

private:
    HINTERNET handle_;
};

std::optional<std::string> WideToUtf8(const std::wstring& value) {
    if (value.empty()) {
        return std::string{};
    }
    const int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(),
                                         static_cast<int>(value.size()), nullptr, 0, nullptr, nullptr);
    if (size <= 0) {
        return std::nullopt;
    }
    std::string result(static_cast<std::size_t>(size), '\0');
    if (WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                            result.data(), size, nullptr, nullptr) != size) {
        return std::nullopt;
    }
    return result;
}

std::optional<std::wstring> Utf8ToWide(const std::string& value) {
    if (value.empty()) {
        return std::wstring{};
    }
    const int size = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(),
                                         static_cast<int>(value.size()), nullptr, 0);
    if (size <= 0) {
        return std::nullopt;
    }
    std::wstring result(static_cast<std::size_t>(size), L'\0');
    if (MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), static_cast<int>(value.size()),
                            result.data(), size) != size) {
        return std::nullopt;
    }
    return result;
}

bool AppendCodePoint(std::string& output, std::uint32_t codePoint) {
    if (codePoint <= 0x7f) {
        output.push_back(static_cast<char>(codePoint));
    } else if (codePoint <= 0x7ff) {
        output.push_back(static_cast<char>(0xc0 | (codePoint >> 6)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else if (codePoint <= 0xffff && (codePoint < 0xd800 || codePoint > 0xdfff)) {
        output.push_back(static_cast<char>(0xe0 | (codePoint >> 12)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else if (codePoint <= 0x10ffff) {
        output.push_back(static_cast<char>(0xf0 | (codePoint >> 18)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 12) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | ((codePoint >> 6) & 0x3f)));
        output.push_back(static_cast<char>(0x80 | (codePoint & 0x3f)));
    } else {
        return false;
    }
    return true;
}

int HexValue(char character) {
    if (character >= '0' && character <= '9') return character - '0';
    if (character >= 'a' && character <= 'f') return character - 'a' + 10;
    if (character >= 'A' && character <= 'F') return character - 'A' + 10;
    return -1;
}

bool ReadJsonCodeUnit(const std::string& json, std::size_t& position, std::uint32_t& result) {
    if (position + 4 > json.size()) {
        return false;
    }
    result = 0;
    for (int digit = 0; digit < 4; ++digit) {
        const int value = HexValue(json[position++]);
        if (value < 0) {
            return false;
        }
        result = (result << 4) | static_cast<std::uint32_t>(value);
    }
    return true;
}

std::optional<std::string> ReadJsonString(const std::string& json, std::size_t& position) {
    if (position >= json.size() || json[position++] != '"') {
        return std::nullopt;
    }

    std::string result;
    while (position < json.size()) {
        const unsigned char character = static_cast<unsigned char>(json[position++]);
        if (character == '"') {
            return result;
        }
        if (character < 0x20) {
            return std::nullopt;
        }
        if (character != '\\') {
            result.push_back(static_cast<char>(character));
            continue;
        }
        if (position >= json.size()) {
            return std::nullopt;
        }

        switch (json[position++]) {
        case '"': result.push_back('"'); break;
        case '\\': result.push_back('\\'); break;
        case '/': result.push_back('/'); break;
        case 'b': result.push_back('\b'); break;
        case 'f': result.push_back('\f'); break;
        case 'n': result.push_back('\n'); break;
        case 'r': result.push_back('\r'); break;
        case 't': result.push_back('\t'); break;
        case 'u': {
            std::uint32_t codePoint = 0;
            if (!ReadJsonCodeUnit(json, position, codePoint)) {
                return std::nullopt;
            }
            if (codePoint >= 0xd800 && codePoint <= 0xdbff) {
                if (position + 2 > json.size() || json[position] != '\\' || json[position + 1] != 'u') {
                    return std::nullopt;
                }
                position += 2;
                std::uint32_t lowSurrogate = 0;
                if (!ReadJsonCodeUnit(json, position, lowSurrogate) ||
                    lowSurrogate < 0xdc00 || lowSurrogate > 0xdfff) {
                    return std::nullopt;
                }
                codePoint = 0x10000 + ((codePoint - 0xd800) << 10) + (lowSurrogate - 0xdc00);
            }
            if (!AppendCodePoint(result, codePoint)) {
                return std::nullopt;
            }
            break;
        }
        default:
            return std::nullopt;
        }
    }
    return std::nullopt;
}

std::wstring UrlEncodeSearchTerm(const std::wstring& value) {
    const auto utf8 = WideToUtf8(value);
    if (!utf8) {
        return {};
    }
    static constexpr wchar_t hex[] = L"0123456789ABCDEF";
    std::wstring encoded;
    for (const unsigned char character : *utf8) {
        if ((character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z') ||
            (character >= '0' && character <= '9') || character == '-' || character == '_' ||
            character == '.' || character == '~') {
            encoded.push_back(static_cast<wchar_t>(character));
        } else {
            encoded.push_back(L'%');
            encoded.push_back(hex[(character >> 4) & 0x0f]);
            encoded.push_back(hex[character & 0x0f]);
        }
    }
    return encoded;
}

std::wstring TrimSearchText(std::wstring value) {
    constexpr std::wstring_view whitespace = L" \t\r\n";
    const std::size_t first = value.find_first_not_of(whitespace);
    if (first == std::wstring::npos) {
        return {};
    }
    const std::size_t last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1);
}

std::wstring StripVideoDecoration(const std::wstring& value) {
    std::wstring lowered = value;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(), [](wchar_t character) {
        if (character >= L'A' && character <= L'Z') {
            return static_cast<wchar_t>(character - L'A' + L'a');
        }
        return character;
    });

    static constexpr std::array<std::wstring_view, 8> videoLabels = {
        L"official visualiser", L"official visualizer", L"official music video", L"official video",
        L"official audio", L"visualiser", L"visualizer", L"music video"
    };
    static constexpr std::array<std::wstring_view, 4> separators = {L" [", L" (", L" - ", L" | "};
    std::size_t decorationPosition = std::wstring::npos;
    for (const auto label : videoLabels) {
        const std::size_t position = lowered.find(label);
        if (position != std::wstring::npos &&
            (decorationPosition == std::wstring::npos || position < decorationPosition)) {
            decorationPosition = position;
        }
    }
    if (decorationPosition == std::wstring::npos) {
        return TrimSearchText(value);
    }

    std::size_t separatorPosition = std::wstring::npos;
    for (const auto separator : separators) {
        const std::size_t position = lowered.rfind(separator, decorationPosition);
        if (position != std::wstring::npos &&
            (separatorPosition == std::wstring::npos || position > separatorPosition)) {
            separatorPosition = position;
        }
    }
    if (separatorPosition == std::wstring::npos) {
        return TrimSearchText(value);
    }
    return TrimSearchText(value.substr(0, separatorPosition));
}

bool HttpGet(const std::wstring& host, INTERNET_PORT port, const std::wstring& path,
             std::size_t maximumSize, std::vector<unsigned char>& response) {
    InternetHandle session(WinHttpOpen(L"wmc2rpc/1.2-alpha", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY,
                                       WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0));
    if (session.Get() == nullptr) {
        return false;
    }
    WinHttpSetTimeouts(session.Get(), 2000, 2000, 2500, 2500);

    InternetHandle connection(WinHttpConnect(session.Get(), host.c_str(), port, 0));
    if (connection.Get() == nullptr) {
        return false;
    }
    InternetHandle request(WinHttpOpenRequest(connection.Get(), L"GET", path.c_str(), nullptr,
                                              WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                                              WINHTTP_FLAG_SECURE));
    if (request.Get() == nullptr ||
        !WinHttpSendRequest(request.Get(), WINHTTP_NO_ADDITIONAL_HEADERS, 0,
                            WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.Get(), nullptr)) {
        return false;
    }

    DWORD statusCode = 0;
    DWORD statusSize = sizeof(statusCode);
    if (!WinHttpQueryHeaders(request.Get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize,
                             WINHTTP_NO_HEADER_INDEX) || statusCode != 200) {
        return false;
    }

    response.clear();
    for (;;) {
        DWORD available = 0;
        if (!WinHttpQueryDataAvailable(request.Get(), &available)) {
            return false;
        }
        if (available == 0) {
            return !response.empty();
        }
        if (response.size() + available > maximumSize) {
            return false;
        }
        const std::size_t offset = response.size();
        response.resize(offset + available);
        DWORD received = 0;
        if (!WinHttpReadData(request.Get(), response.data() + offset, available, &received)) {
            return false;
        }
        response.resize(offset + received);
        if (received == 0) {
            return !response.empty();
        }
    }
}

bool IsSupportedImage(const std::vector<unsigned char>& bytes) {
    static constexpr unsigned char pngSignature[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    const bool png = bytes.size() >= sizeof(pngSignature) &&
                     std::equal(std::begin(pngSignature), std::end(pngSignature), bytes.begin());
    const bool jpeg = bytes.size() >= 3 && bytes[0] == 0xff && bytes[1] == 0xd8 && bytes[2] == 0xff;
    const bool gif = bytes.size() >= 6 &&
                     (std::string_view(reinterpret_cast<const char*>(bytes.data()), 6) == "GIF87a" ||
                      std::string_view(reinterpret_cast<const char*>(bytes.data()), 6) == "GIF89a");
    const bool webp = bytes.size() >= 12 && std::string_view(reinterpret_cast<const char*>(bytes.data()), 4) == "RIFF" &&
                      std::string_view(reinterpret_cast<const char*>(bytes.data() + 8), 4) == "WEBP";
    return png || jpeg || gif || webp;
}

bool EnsureDirectory(const std::wstring& path) {
    if (CreateDirectoryW(path.c_str(), nullptr)) {
        return true;
    }
    return GetLastError() == ERROR_ALREADY_EXISTS;
}

bool WriteFileContents(const std::wstring& path, const std::string& contents) {
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    std::size_t offset = 0;
    bool success = true;
    while (offset < contents.size()) {
        const DWORD requested = static_cast<DWORD>(std::min<std::size_t>(contents.size() - offset, MAXDWORD));
        DWORD written = 0;
        if (!WriteFile(file, contents.data() + offset, requested, &written, nullptr) || written == 0) {
            success = false;
            break;
        }
        offset += written;
    }
    CloseHandle(file);
    return success;
}

std::wstring DebugCoverPath() {
    const DWORD size = GetEnvironmentVariableW(L"LOCALAPPDATA", nullptr, 0);
    if (size == 0) {
        return {};
    }
    std::wstring root(size, L'\0');
    const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", root.data(), size);
    if (length == 0 || length >= size) {
        return {};
    }
    root.resize(length);

    const std::wstring appDirectory = root + L"\\wmc2rpc";
    const std::wstring debugDirectory = appDirectory + L"\\debug-cover-images";
    const std::wstring processDirectory = debugDirectory + L"\\" + std::to_wstring(GetCurrentProcessId());
    if (!EnsureDirectory(appDirectory) || !EnsureDirectory(debugDirectory) || !EnsureDirectory(processDirectory)) {
        return {};
    }
    return processDirectory + L"\\current-cover.b64";
}

} // namespace

std::optional<std::wstring> ParseItunesArtworkUrl(const std::string& response) {
    constexpr std::string_view key = "\"artworkUrl100\"";
    std::size_t searchPosition = 0;
    while ((searchPosition = response.find(key, searchPosition)) != std::string::npos) {
        std::size_t position = searchPosition + key.size();
        searchPosition = position;
        while (position < response.size() && (response[position] == ' ' || response[position] == '\t' ||
                                               response[position] == '\r' || response[position] == '\n')) {
            ++position;
        }
        if (position >= response.size() || response[position++] != ':') {
            continue;
        }
        while (position < response.size() && (response[position] == ' ' || response[position] == '\t' ||
                                               response[position] == '\r' || response[position] == '\n')) {
            ++position;
        }

        auto url = ReadJsonString(response, position);
        searchPosition = position;
        if (!url || url->rfind("https://", 0) != 0) {
            continue;
        }
        constexpr std::string_view smallImageSize = "100x100bb";
        if (const std::size_t sizePosition = url->find(smallImageSize); sizePosition != std::string::npos) {
            url->replace(sizePosition, smallImageSize.size(), "600x600bb");
        }
        return Utf8ToWide(*url);
    }
    return std::nullopt;
}

std::vector<std::wstring> BuildMusicArtworkSearchTerms(const std::wstring& title, const std::wstring& artist) {
    std::wstring trackTitle = TrimSearchText(title);
    std::wstring searchArtist = TrimSearchText(artist);
    bool splitCombinedTitle = false;
    if (searchArtist.empty()) {
        const std::size_t separator = trackTitle.find(L" - ");
        if (separator != std::wstring::npos) {
            std::wstring possibleArtist = TrimSearchText(trackTitle.substr(0, separator));
            std::wstring possibleTitle = TrimSearchText(trackTitle.substr(separator + 3));
            if (!possibleArtist.empty() && !possibleTitle.empty()) {
                searchArtist = std::move(possibleArtist);
                trackTitle = std::move(possibleTitle);
                splitCombinedTitle = true;
            }
        }
    }

    const std::wstring cleanTitle = StripVideoDecoration(trackTitle);
    std::vector<std::wstring> terms;
    const auto addUnique = [&terms](std::wstring term) {
        term = TrimSearchText(std::move(term));
        if (!term.empty() && std::find(terms.begin(), terms.end(), term) == terms.end()) {
            terms.push_back(std::move(term));
        }
    };
    if (!searchArtist.empty() && !cleanTitle.empty()) {
        addUnique(searchArtist + L" " + cleanTitle);
    }
    addUnique(cleanTitle);
    if (!searchArtist.empty() && trackTitle != cleanTitle) {
        addUnique(searchArtist + L" " + trackTitle);
    }
    addUnique(trackTitle);
    if (splitCombinedTitle) {
        addUnique(title);
    }
    return terms;
}

std::string EncodeBase64(const std::vector<unsigned char>& bytes) {
    static constexpr char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string encoded;
    encoded.reserve(((bytes.size() + 2) / 3) * 4);
    for (std::size_t index = 0; index < bytes.size(); index += 3) {
        const std::uint32_t first = bytes[index];
        const std::uint32_t second = index + 1 < bytes.size() ? bytes[index + 1] : 0;
        const std::uint32_t third = index + 2 < bytes.size() ? bytes[index + 2] : 0;
        const std::uint32_t block = (first << 16) | (second << 8) | third;
        encoded.push_back(alphabet[(block >> 18) & 0x3f]);
        encoded.push_back(alphabet[(block >> 12) & 0x3f]);
        encoded.push_back(index + 1 < bytes.size() ? alphabet[(block >> 6) & 0x3f] : '=');
        encoded.push_back(index + 2 < bytes.size() ? alphabet[block & 0x3f] : '=');
    }
    return encoded;
}

std::wstring LookupMusicArtworkUrl(const std::wstring& title, const std::wstring& artist) {
    constexpr std::size_t maximumSearchAttempts = 2;
    std::size_t searchAttempts = 0;
    for (const auto& term : BuildMusicArtworkSearchTerms(title, artist)) {
        if (searchAttempts >= maximumSearchAttempts) {
            break;
        }
        ++searchAttempts;
        const std::wstring path = L"/search?entity=song&limit=10&term=" + UrlEncodeSearchTerm(term);
        std::vector<unsigned char> response;
        if (!HttpGet(itunesHost, INTERNET_DEFAULT_HTTPS_PORT, path, maximumResponseSize, response)) {
            continue;
        }
        const std::string json(response.begin(), response.end());
        const auto imageUrl = ParseItunesArtworkUrl(json);
        if (imageUrl) {
            return *imageUrl;
        }
    }
    return {};
}

bool SaveCoverImageAsBase64(const std::wstring& imageUrl, std::wstring& outputPath) {
    URL_COMPONENTS components{};
    components.dwStructSize = sizeof(components);
    components.dwSchemeLength = static_cast<DWORD>(-1);
    components.dwHostNameLength = static_cast<DWORD>(-1);
    components.dwUrlPathLength = static_cast<DWORD>(-1);
    components.dwExtraInfoLength = static_cast<DWORD>(-1);
    if (!WinHttpCrackUrl(imageUrl.c_str(), static_cast<DWORD>(imageUrl.size()), 0, &components) ||
        components.nScheme != INTERNET_SCHEME_HTTPS || components.dwHostNameLength == 0) {
        return false;
    }
    const std::wstring host(components.lpszHostName, components.dwHostNameLength);
    std::wstring path(components.lpszUrlPath, components.dwUrlPathLength);
    if (components.dwExtraInfoLength != 0) {
        path.append(components.lpszExtraInfo, components.dwExtraInfoLength);
    }
    std::vector<unsigned char> image;
    if (!HttpGet(host, components.nPort, path, maximumCoverImageSize, image) || !IsSupportedImage(image)) {
        return false;
    }

    const std::wstring pathOnDisk = DebugCoverPath();
    if (pathOnDisk.empty() || !WriteFileContents(pathOnDisk, EncodeBase64(image))) {
        return false;
    }
    outputPath = pathOnDisk;
    return true;
}

} // namespace wmc2rpc
