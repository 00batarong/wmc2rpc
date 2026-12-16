#pragma once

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

} // namespace wmc2rpc