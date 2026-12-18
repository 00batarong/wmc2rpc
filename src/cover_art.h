#pragma once

#include <optional>
#include <string>
#include <vector>

namespace wmc2rpc {

std::optional<std::wstring> ParseItunesArtworkUrl(const std::string& response);
std::vector<std::wstring> BuildMusicArtworkSearchTerms(const std::wstring& title, const std::wstring& artist);
std::string EncodeBase64(const std::vector<unsigned char>& bytes);
std::wstring LookupMusicArtworkUrl(const std::wstring& title, const std::wstring& artist);
bool SaveCoverImageAsBase64(const std::wstring& imageUrl, std::wstring& outputPath);

} // namespace wmc2rpc
