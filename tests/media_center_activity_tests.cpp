#include "media_center.h"

#include <chrono>
#include <iostream>

int main() {
    wmc2rpc::MediaCenterActivity track;
    track.title = L"What I Need";
    track.artist = L"Paper Skies";
    track.kind = wmc2rpc::MediaKind::Audio;
    track.status = wmc2rpc::PlaybackStatus::Playing;

    wmc2rpc::MediaCenterActivity fallback;
    fallback.title = L"Windows Media Center";
    fallback.status = wmc2rpc::PlaybackStatus::Idle;
    wmc2rpc::MediaCenterActivity playingFallback = fallback;
    playingFallback.status = wmc2rpc::PlaybackStatus::Playing;

    if (!wmc2rpc::IsGenericFallbackActivity(fallback) ||
        !wmc2rpc::IsGenericFallbackActivity(playingFallback) ||
        !wmc2rpc::IsLastKnownActivityRecent(track, std::chrono::seconds(2)) ||
        wmc2rpc::IsLastKnownActivityRecent(track, std::chrono::seconds(15)) ||
        wmc2rpc::IsLastKnownActivityRecent(fallback, std::chrono::seconds(2)) ||
        !wmc2rpc::ShouldRetainLastKnownActivity(fallback, track, std::chrono::seconds(2)) ||
        wmc2rpc::ShouldRetainLastKnownActivity(fallback, track, std::chrono::seconds(15)) ||
        wmc2rpc::ShouldRetainLastKnownActivity(track, fallback, std::chrono::seconds(2)) ||
        wmc2rpc::ShouldRetainLastKnownActivity(fallback, fallback, std::chrono::seconds(2))) {
        std::cerr << "Transient generic activity retention checks failed.\n";
        return 1;
    }

    std::cout << "Transient generic activity retention checks passed.\n";
    return 0;
}