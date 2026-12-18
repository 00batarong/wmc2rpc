#pragma once

#include <chrono>
#include <string>

#include "media_center.h"

namespace wmc2rpc {

std::string NarrowClientId(const std::wstring& clientId);

class DiscordRpc {
public:
    explicit DiscordRpc(std::string clientId);
    ~DiscordRpc();

    DiscordRpc(const DiscordRpc&) = delete;
    DiscordRpc& operator=(const DiscordRpc&) = delete;

    bool Connect();
    bool IsConnected();
    bool SetActivity(const MediaCenterActivity& activity);
    bool ClearActivity();

private:
    bool SendFrame(unsigned int opcode, const std::string& payload);
    bool ReadFrame(unsigned int& opcode, std::string& payload, unsigned int timeoutMs);
    bool ReadExact(char* data, unsigned int length, std::chrono::steady_clock::time_point deadline);
    void Disconnect();

    std::string clientId_;
    void* pipe_ = nullptr;
    unsigned long long nonce_ = 0;
};

} // namespace wmc2rpc