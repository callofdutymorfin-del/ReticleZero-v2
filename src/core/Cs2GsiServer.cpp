// WinSock2 must be included before <windows.h> on MSVC
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>

#include "Cs2GsiServer.h"
#include "CrosshairConfig.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <map>
#include <sstream>
#include <variant>
#include <vector>

namespace rz {

namespace {

// Self-contained minimal JSON DOM for parsing CS2 GSI POST payloads (zero third-party libs)
struct GsiJson;
using GsiObject = std::map<std::string, GsiJson>;
using GsiArray  = std::vector<GsiJson>;

struct GsiJson {
    std::variant<std::nullptr_t, bool, double, std::string, GsiArray, GsiObject> value = nullptr;

    bool IsObject() const { return std::holds_alternative<GsiObject>(value); }
    bool IsString() const { return std::holds_alternative<std::string>(value); }
    bool IsNumber() const { return std::holds_alternative<double>(value); }
    bool IsBool()   const { return std::holds_alternative<bool>(value); }

    const GsiObject& AsObject() const { return std::get<GsiObject>(value); }
    const std::string& AsString() const { return std::get<std::string>(value); }
    double AsNumber(double fb = 0.0) const { return IsNumber() ? std::get<double>(value) : fb; }
    bool AsBool(bool fb = false) const { return IsBool() ? std::get<bool>(value) : fb; }

    const GsiJson* Find(const std::string& key) const {
        if (!IsObject()) return nullptr;
        const auto& obj = AsObject();
        auto it = obj.find(key);
        return (it != obj.end()) ? &it->second : nullptr;
    }
};

class GsiJsonParser {
public:
    explicit GsiJsonParser(const std::string& src) : src_(src) {}

    bool Parse(GsiJson& out) {
        SkipWs();
        if (!ParseValue(out)) return false;
        SkipWs();
        return true;
    }

private:
    const std::string& src_;
    size_t pos_ = 0;

    void SkipWs() {
        while (pos_ < src_.size() && std::isspace(static_cast<unsigned char>(src_[pos_]))) {
            ++pos_;
        }
    }

    bool Match(char expected) {
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == expected) {
            ++pos_;
            return true;
        }
        return false;
    }

    bool ParseValue(GsiJson& out) {
        SkipWs();
        if (pos_ >= src_.size()) return false;
        const char c = src_[pos_];
        if (c == '{') return ParseObject(out);
        if (c == '[') return ParseArray(out);
        if (c == '"') {
            std::string str;
            if (!ParseString(str)) return false;
            out.value = std::move(str);
            return true;
        }
        if (c == 't' && src_.compare(pos_, 4, "true") == 0) {
            pos_ += 4;
            out.value = true;
            return true;
        }
        if (c == 'f' && src_.compare(pos_, 5, "false") == 0) {
            pos_ += 5;
            out.value = false;
            return true;
        }
        if (c == 'n' && src_.compare(pos_, 4, "null") == 0) {
            pos_ += 4;
            out.value = nullptr;
            return true;
        }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
            return ParseNumber(out);
        }
        return false;
    }

    bool ParseObject(GsiJson& out) {
        if (!Match('{')) return false;
        GsiObject obj;
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == '}') {
            ++pos_;
            out.value = std::move(obj);
            return true;
        }
        while (pos_ < src_.size()) {
            SkipWs();
            std::string key;
            if (!ParseString(key)) return false;
            if (!Match(':')) return false;
            GsiJson val;
            if (!ParseValue(val)) return false;
            obj.emplace(std::move(key), std::move(val));
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (Match('}')) {
                out.value = std::move(obj);
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseArray(GsiJson& out) {
        if (!Match('[')) return false;
        GsiArray arr;
        SkipWs();
        if (pos_ < src_.size() && src_[pos_] == ']') {
            ++pos_;
            out.value = std::move(arr);
            return true;
        }
        while (pos_ < src_.size()) {
            GsiJson val;
            if (!ParseValue(val)) return false;
            arr.push_back(std::move(val));
            SkipWs();
            if (pos_ < src_.size() && src_[pos_] == ',') {
                ++pos_;
                continue;
            }
            if (Match(']')) {
                out.value = std::move(arr);
                return true;
            }
            return false;
        }
        return false;
    }

    bool ParseString(std::string& out) {
        if (pos_ >= src_.size() || src_[pos_] != '"') return false;
        ++pos_;
        out.clear();
        while (pos_ < src_.size()) {
            char c = src_[pos_++];
            if (c == '"') return true;
            if (c == '\\') {
                if (pos_ >= src_.size()) return false;
                char esc = src_[pos_++];
                switch (esc) {
                    case '"':  out.push_back('"');  break;
                    case '\\': out.push_back('\\'); break;
                    case '/':  out.push_back('/');  break;
                    case 'n':  out.push_back('\n'); break;
                    case 'r':  out.push_back('\r'); break;
                    case 't':  out.push_back('\t'); break;
                    default:   out.push_back(esc);  break;
                }
            } else {
                out.push_back(c);
            }
        }
        return false;
    }

    bool ParseNumber(GsiJson& out) {
        const size_t start = pos_;
        if (src_[pos_] == '-') ++pos_;
        while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        if (pos_ < src_.size() && src_[pos_] == '.') {
            ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        if (pos_ < src_.size() && (src_[pos_] == 'e' || src_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < src_.size() && (src_[pos_] == '+' || src_[pos_] == '-')) ++pos_;
            while (pos_ < src_.size() && std::isdigit(static_cast<unsigned char>(src_[pos_]))) ++pos_;
        }
        try {
            out.value = std::stod(src_.substr(start, pos_ - start));
            return true;
        } catch (...) {
            return false;
        }
    }
};

std::string ReadHttpRequestBody(SOCKET client) {
    constexpr size_t kMaxPayloadBytes = 512 * 1024;
    DWORD recvTimeoutMs = 400;
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&recvTimeoutMs), sizeof(recvTimeoutMs));

    std::string raw;
    raw.reserve(4096);
    char buf[4096];

    size_t headerEnd = std::string::npos;
    size_t contentLength = 0;

    while (raw.size() < kMaxPayloadBytes) {
        const int n = recv(client, buf, sizeof(buf), 0);
        if (n <= 0) break;
        raw.append(buf, static_cast<size_t>(n));

        if (headerEnd == std::string::npos) {
            headerEnd = raw.find("\r\n\r\n");
            if (headerEnd != std::string::npos) {
                std::string headersLower = raw.substr(0, headerEnd);
                std::transform(headersLower.begin(), headersLower.end(), headersLower.begin(),
                    [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                const size_t clPos = headersLower.find("content-length:");
                if (clPos != std::string::npos) {
                    const size_t lineEnd = headersLower.find("\r\n", clPos);
                    const std::string valStr = headersLower.substr(clPos + 15, (lineEnd == std::string::npos ? headersLower.size() : lineEnd) - (clPos + 15));
                    try {
                        contentLength = static_cast<size_t>(std::stoul(valStr));
                    } catch (...) {
                        contentLength = 0;
                    }
                }
            }
        }

        if (headerEnd != std::string::npos) {
            const size_t bodyBytes = raw.size() - (headerEnd + 4);
            if (contentLength == 0 || bodyBytes >= contentLength) {
                break;
            }
        }
    }

    if (headerEnd == std::string::npos) {
        return {};
    }
    return raw.substr(headerEnd + 4);
}

} // namespace

Cs2GsiServer::~Cs2GsiServer() {
    Stop();
}

bool Cs2GsiServer::Start(StateCallback onUpdate, uint16_t port) {
    Stop();
    callback_ = std::move(onUpdate);
    port_ = port;
    running_.store(true);
    worker_ = std::thread(&Cs2GsiServer::ServerLoop, this);
    return true;
}

void Cs2GsiServer::Stop() {
    running_.store(false);
    if (worker_.joinable()) {
        worker_.join();
    }
    listening_.store(false);
}

Cs2LiveState Cs2GsiServer::GetState() const {
    std::lock_guard<std::mutex> lock(stateMutex_);
    Cs2LiveState copy = state_;
    const uint64_t now = GetTickCount64();
    // Mark disconnected if CS2 heartbeat has been silent for > 35 seconds
    if (copy.connected && copy.lastPacketTickMs > 0 && (now - copy.lastPacketTickMs) > 35000ULL) {
        copy.connected = false;
        copy.isScoped = false;
    }
    return copy;
}

bool Cs2GsiServer::ParseGsiPayload(const std::string& jsonBody, Cs2LiveState& outState) const {
    if (jsonBody.empty()) return false;

    GsiJson root;
    GsiJsonParser parser(jsonBody);
    if (!parser.Parse(root) || !root.IsObject()) {
        return false;
    }

    outState.connected = true;
    outState.lastPacketTickMs = GetTickCount64();
    outState.isScoped = false;

    const GsiJson* player = root.Find("player");
    if (!player || !player->IsObject()) {
        return true; // Heartbeat/menu packet (connected to CS2, no active player weapon yet)
    }

    // Check optional player.state scope fields if reported by GSI
    if (const GsiJson* pState = player->Find("state"); pState && pState->IsObject()) {
        if (const GsiJson* scoped = pState->Find("scoped"); scoped) {
            if ((scoped->IsBool() && scoped->AsBool()) || (scoped->IsNumber() && scoped->AsNumber() > 0.0)) {
                outState.isScoped = true;
            }
        }
        if (const GsiJson* zoom = pState->Find("zoom_level"); zoom && zoom->IsNumber() && zoom->AsNumber() > 0.0) {
            outState.isScoped = true;
        }
    }

    if (const GsiJson* weapons = player->Find("weapons"); weapons && weapons->IsObject()) {
        for (const auto& [slotKey, wVal] : weapons->AsObject()) {
            (void)slotKey;
            if (!wVal.IsObject()) continue;
            const GsiJson* st = wVal.Find("state");
            if (!st || !st->IsString()) continue;
            const std::string& stateStr = st->AsString();
            if (stateStr == "active" || stateStr == "reloading") {
                if (const GsiJson* nameVal = wVal.Find("name"); nameVal && nameVal->IsString()) {
                    outState.rawWeaponName = nameVal->AsString();
                    outState.normalizedWeapon = NormalizeCs2WeaponKey(outState.rawWeaponName);
                }
                if (const GsiJson* scoped = wVal.Find("scoped"); scoped) {
                    if ((scoped->IsBool() && scoped->AsBool()) || (scoped->IsNumber() && scoped->AsNumber() > 0.0)) {
                        outState.isScoped = true;
                    }
                }
                if (stateStr == "active") {
                    break;
                }
            }
        }
    }

    return true;
}

void Cs2GsiServer::ServerLoop() {
    WSADATA wsaData{};
    if (WSAStartup(MAKEWORD(2, 2), &wsaData) != 0) {
        return;
    }

    SOCKET listenSock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (listenSock == INVALID_SOCKET) {
        WSACleanup();
        return;
    }

    BOOL reuse = TRUE;
    setsockopt(listenSock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    inet_pton(AF_INET, "127.0.0.1", &addr.sin_addr);

    if (bind(listenSock, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR ||
        listen(listenSock, 8) == SOCKET_ERROR) {
        closesocket(listenSock);
        WSACleanup();
        return;
    }

    listening_.store(true);

    static constexpr char kHttpOkResponse[] =
        "HTTP/1.1 200 OK\r\n"
        "Content-Type: text/plain\r\n"
        "Content-Length: 2\r\n"
        "Connection: close\r\n"
        "\r\n"
        "OK";

    uint64_t lastTimeoutCheckMs = GetTickCount64();

    while (running_.load()) {
        fd_set readSet{};
        FD_ZERO(&readSet);
        FD_SET(listenSock, &readSet);

        timeval tv{};
        tv.tv_sec = 0;
        tv.tv_usec = 250000; // 250ms poll for responsive shutdown with ~0% CPU

        const int ready = select(0, &readSet, nullptr, nullptr, &tv);
        if (ready > 0 && FD_ISSET(listenSock, &readSet)) {
            SOCKET client = accept(listenSock, nullptr, nullptr);
            if (client != INVALID_SOCKET) {
                const std::string body = ReadHttpRequestBody(client);
                send(client, kHttpOkResponse, static_cast<int>(sizeof(kHttpOkResponse) - 1), 0);
                closesocket(client);

                Cs2LiveState parsed{};
                {
                    std::lock_guard<std::mutex> lock(stateMutex_);
                    parsed = state_;
                }

                if (ParseGsiPayload(body, parsed)) {
                    bool changed = false;
                    {
                        std::lock_guard<std::mutex> lock(stateMutex_);
                        changed = (state_.connected != parsed.connected) ||
                                  (state_.normalizedWeapon != parsed.normalizedWeapon) ||
                                  (state_.rawWeaponName != parsed.rawWeaponName) ||
                                  (state_.isScoped != parsed.isScoped);
                        state_ = parsed;
                    }
                    if (changed && callback_) {
                        callback_(parsed);
                    }
                }
            }
        }

        // Periodically expire stale connection state when CS2 exits
        const uint64_t now = GetTickCount64();
        if (now - lastTimeoutCheckMs >= 3000ULL) {
            lastTimeoutCheckMs = now;
            bool disconnectedNow = false;
            Cs2LiveState snapshot{};
            {
                std::lock_guard<std::mutex> lock(stateMutex_);
                if (state_.connected && state_.lastPacketTickMs > 0 && (now - state_.lastPacketTickMs) > 35000ULL) {
                    state_.connected = false;
                    state_.isScoped = false;
                    snapshot = state_;
                    disconnectedNow = true;
                }
            }
            if (disconnectedNow && callback_) {
                callback_(snapshot);
            }
        }
    }

    closesocket(listenSock);
    listening_.store(false);
    WSACleanup();
}

} // namespace rz
