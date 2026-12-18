#include "cover_art.h"

#include <iostream>
#include <string>
#include <vector>

namespace {

bool Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << message << '\n';
    }
    return condition;
}

} // namespace

int main() {
    const auto artworkUrl = wmc2rpc::ParseItunesArtworkUrl(
        R"({"results":[{"artworkUrl100":"https://is1-ssl.mzstatic.com/image/100x100bb.jpg"}]})");
    const auto escapedUrl = wmc2rpc::ParseItunesArtworkUrl(
        R"({"results":[{"artworkUrl100":"https://example.test/a\u0026b/100x100bb.jpg"}]})");
    const auto laterResultUrl = wmc2rpc::ParseItunesArtworkUrl(
        R"({"results":[{"artworkUrl100":"http://example.test/no-cover.jpg"},{"artworkUrl100":"https://example.test/cover/100x100bb.jpg"}]})");
    const auto videoTitleTerms = wmc2rpc::BuildMusicArtworkSearchTerms(
        L"Ninajirachi & Porter Robinson - WannaCry [Official Visualiser]", L"");
    const auto separateMetadataTerms = wmc2rpc::BuildMusicArtworkSearchTerms(
        L"WannaCry (Official Music Video)", L"Ninajirachi & Porter Robinson");
    if (!Check(artworkUrl == L"https://is1-ssl.mzstatic.com/image/600x600bb.jpg",
               "The iTunes artwork URL was not parsed or normalized.") ||
        !Check(escapedUrl == L"https://example.test/a&b/600x600bb.jpg",
               "Escaped JSON URL characters were not decoded.") ||
        !Check(laterResultUrl == L"https://example.test/cover/600x600bb.jpg",
               "A later valid iTunes result was ignored after an unsupported artwork URL.") ||
        !Check(!videoTitleTerms.empty() &&
                   videoTitleTerms.front() == L"Ninajirachi & Porter Robinson WannaCry",
               "A combined artist/title caption with a visualiser label was not normalized.") ||
        !Check(!separateMetadataTerms.empty() &&
                   separateMetadataTerms.front() == L"Ninajirachi & Porter Robinson WannaCry",
               "Separate artist/title metadata with a video label was not normalized.") ||
        !Check(!wmc2rpc::ParseItunesArtworkUrl(
                   R"({"results":[{"artworkUrl100":"http://example.test/cover.jpg"}]})"),
               "A non-HTTPS artwork URL was accepted.") ||
        !Check(!wmc2rpc::ParseItunesArtworkUrl(R"({"results":[]})"),
               "A response without artwork unexpectedly produced a URL.") ||
        !Check(wmc2rpc::EncodeBase64({}) == "", "Empty Base64 input was not handled.") ||
        !Check(wmc2rpc::EncodeBase64({'M'}) == "TQ==", "Single-byte Base64 encoding failed.") ||
        !Check(wmc2rpc::EncodeBase64({'M', 'a'}) == "TWE=", "Two-byte Base64 encoding failed.") ||
        !Check(wmc2rpc::EncodeBase64({'M', 'a', 'n'}) == "TWFu", "Three-byte Base64 encoding failed.")) {
        return 1;
    }

    std::cout << "Cover-art URL parsing and Base64 encoding tests passed.\n";
    return 0;
}
