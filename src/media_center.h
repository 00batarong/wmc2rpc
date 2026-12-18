#pragma once

#include <chrono>
#include <optional>
#include <string>

namespace wmc2rpc {

enum class MediaKind {
    Video,
    Audio
};

enum class PlaybackStatus {
    Idle,
    Playing,
    Paused,
    Recording,
    Stopped
};

struct MediaCenterActivity {
    std::wstring title;
    std::wstring artist;
    MediaKind kind = MediaKind::Video;
    PlaybackStatus status = PlaybackStatus::Idle;
    std::optional<long long> elapsedSeconds;
    std::optional<long long> durationSeconds;
};

std::optional<MediaCenterActivity> FindMediaCenterActivity();
std::optional<MediaCenterActivity> ReadMediaCenterAddInActivity();
bool IsGenericFallbackActivity(const MediaCenterActivity& activity);
bool IsLastKnownActivityRecent(const MediaCenterActivity& lastKnown,
                               std::chrono::seconds fallbackDuration);
bool ShouldRetainLastKnownActivity(const MediaCenterActivity& observed,
                                   const MediaCenterActivity& lastKnown,
                                   std::chrono::seconds fallbackDuration);

} // namespace wmc2rpc