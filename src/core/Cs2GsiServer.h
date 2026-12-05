#pragma once

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <atomic>

namespace rz {

struct Cs2LiveState {
    bool connected = false;
    std::string rawWeaponName;     // e.g. "weapon_ak47", "weapon_knife_karambit"
    std::string normalizedWeapon;  // e.g. "weapon_ak47", "weapon_knife"
    bool isScoped = false;
    uint64_t lastPacketTickMs = 0;
};

// Lightweight zero-dependency local HTTP listener using native WinSock2 (ws2_32.lib).
// Listens strictly on loopback 127.0.0.1:59873 for Valve's official CS2 GSI POST payloads.
// 100% external and VAC-safe (zero memory reading, zero DLL injection).
class Cs2GsiServer {
public:
    static constexpr uint16_t kDefaultPort = 59873;

    using StateCallback = std::function<void(const Cs2LiveState&)>;

    Cs2GsiServer() = default;
    ~Cs2GsiServer();

    Cs2GsiServer(const Cs2GsiServer&) = delete;
    Cs2GsiServer& operator=(const Cs2GsiServer&) = delete;

    bool Start(StateCallback onUpdate, uint16_t port = kDefaultPort);
    void Stop();

    Cs2LiveState GetState() const;
    bool IsListening() const noexcept { return listening_.load(); }

private:
    void ServerLoop();
    bool ParseGsiPayload(const std::string& jsonBody, Cs2LiveState& outState) const;

    StateCallback callback_;
    uint16_t port_ = kDefaultPort;
    std::atomic<bool> running_{ false };
    std::atomic<bool> listening_{ false };
    std::thread worker_;

    mutable std::mutex stateMutex_;
    Cs2LiveState state_{};
};

} // namespace rz
