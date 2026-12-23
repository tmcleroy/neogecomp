// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp (and the author's CPS-3 toolkit, not yet public).
//
// Online play: the socket, the handshake, and rollback over the network (netplay.h)
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#include "netplay.h"
#include "log_later.h"

#include "../recomp-common/launcher/src/online.h"
#include "../recomp-common/launcher/src/run_program.h"
#include "../runtime/game.h"

#include <SDL3/SDL.h>

#include <zlib.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <random>
#include <thread>

using namespace neogecomp;

#ifndef RECOMP_VERSION
#define RECOMP_VERSION "dev"
#endif

namespace port {

namespace {
    uint64_t NowMs() {
        return static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
    }

    // The packets: "SKNP", what kind, then the kind's fields, little-endian (cps2recomp's are "C2NP": the two never
    // take each other's)
    constexpr uint8_t kMagic[4] = {'S', 'K', 'N', 'P'};
    enum Kind : uint8_t {
        kHello = 1,   // joining -> host: the protocol, the game and its build
        kWelcome = 2, // host -> joining: the delay, the board settings, the features that change play
        kRefuse = 3,  // either: why not (and the match is over)
        kControls = 4, // either: controls, and the rest of what each frame says (Netplay::SendInputs)
        kBye = 5,     // either: this side has left
        kPunch = 6,   // host -> joining, before the hello: nothing, but it opens the host's router to them
        kPiece = 7,   // host -> joining: a piece of the game's state as the match begins (Netplay::state)
        kPieceAck = 8, // joining -> host: how many pieces have come, all before that one
        kChat = 9,    // either: a line of the chat, by its number
        kChatAck = 10, // either: how many lines of the chat have come, all before that one
        kWatchHello = 15,    // viewer -> host: the protocol, the game and its build, and the viewer's token (the service gave it)
        kWatchControls = 16, // host -> viewer: the real controls of the match's frames from one on, and every second's hash
        kWatchAck = 17,      // viewer -> host: how many pieces of the game have come, and the frames it has the controls of
        kRelay = 18,  // either: the packets between the two go through this side's relay (for the RELAY tag; a copy
                      // without it ignores it, as any kind it doesn't know. 18 as cps2recomp's)
    };

    // A name or a line of the chat as the screen's font has it (ASCII's letters, digits and marks), at most `most` of
    // them, spaces at its ends taken off
    std::string Printable(const std::string &text, size_t most) {
        std::string out;
        for (const char c : text) {
            if (out.size() < most && c >= 32 && c < 127) {
                out += c;
            }
        }
        const size_t start = out.find_first_not_of(' ');
        return start == std::string::npos ? std::string() : out.substr(start, out.find_last_not_of(' ') - start + 1);
    }

    struct Writer {
        std::vector<uint8_t> out;
        explicit Writer(Kind kind) {
            out.assign(kMagic, kMagic + 4);
            out.push_back(kind);
        }
        void U8(uint8_t v) { out.push_back(v); }
        void U16(uint16_t v) { U8(static_cast<uint8_t>(v)); U8(static_cast<uint8_t>(v >> 8)); }
        void U32(uint32_t v) { U16(static_cast<uint16_t>(v)); U16(static_cast<uint16_t>(v >> 16)); }
        void Text(const std::string &s) {
            U16(static_cast<uint16_t>(s.size()));
            out.insert(out.end(), s.begin(), s.end());
        }
        void Bytes(const void *p, size_t n) {
            U16(static_cast<uint16_t>(n));
            out.insert(out.end(), static_cast<const uint8_t *>(p), static_cast<const uint8_t *>(p) + n);
        }
    };
    struct Reader {
        const uint8_t *at, *end;
        bool ok = true;
        Reader(const uint8_t *data, size_t size, size_t from = 5) : at(data + from), end(data + size) {} // (after the magic and kind)
        bool Has(size_t n) {
            ok = ok && static_cast<size_t>(end - at) >= n;
            return ok;
        }
        uint8_t U8() { return Has(1) ? *at++ : 0; }
        uint16_t U16() { const uint16_t lo = U8(); return static_cast<uint16_t>(lo | U8() << 8); }
        uint32_t U32() { const uint32_t lo = U16(); return lo | static_cast<uint32_t>(U16()) << 16; }
        std::string Text() {
            const size_t n = U16();
            if (!Has(n)) {
                return "";
            }
            std::string s(reinterpret_cast<const char *>(at), n);
            at += n;
            return s;
        }
    };

    // Which features the joining side takes from the host: those that change how the game plays (the Game page's:
    // free play; and the Training mode page's tools, for a training session the host starts). Each player's own: how the picture is shown (the Arcade monitor
    // page's too: online, the frames keep the board's pace, never the screen's), how the sound is
    // (the Sound page's filter), and what is only drawn over it (the input display, the speed readout, the hit boxes:
    // a co-op match is not made unfair by them, as cps2recomp's shooting games have it). Off for both: the training
    // tools and cheats that change the game (out of harm, endless ships and bombs, a start at a stage, the practice
    // point, rewind, fast forward; the Dummy page's: online, player 2 is the other player), and run-ahead and the input lag readout (rollback does what they do, with the
    // game kept the same way).
    enum class Share { Host, Own, Off };
    Share Shared(const recomp::FeatureInfo &feature) {
        const std::string category = feature.category, name = feature.name;
        if (name == "run_ahead" || name == "early_frame" || name == "one_frame_less" || name == "input_lag") {
            return Share::Own; // (each player's own picture/latency; never changes the match's game state)
        }
        if (name == "select_time") {
            return Share::Off; // (a side could keep the other waiting for ever)
        }
        if (name == "widescreen") {
            return Share::Off; // Widescreen changes movement limits. Keep online matches on the original rules.
        }
        if (name == "system_mode") {
            return Share::Off; // (online matches always run in MVS arcade mode so both players stay in sync)
        }
        if (name == "online_first_to") {
            return Share::Host; // (the set's format: the host's choice, port/first_to.h)
        }
        if (name == "hit_boxes") {
            return Share::Host; // (shown in a training session the host starts, on both screens, as cps2recomp's Training page
                                // has them online; drawn only in one: boxesAllowed, port/main.cpp. The boxes' colours stay
                                // each player's own)
        }
        if (name.rfind("training_", 0) == 0) {
            return Share::Host; // (the Training mode page's tools, runtime/fight.cpp: the host's, for a training session
                                // started online; they work only in one, so a match in versus is as it was)
        }
        if (name == "keep_awake") {
            return Share::Own; // (on the Game page, but this machine's: how its processor waits)
        }
        if (name == "match_replays" || category == "Replay viewer") {
            return Share::Own; // (on the Replays tab: what this side keeps of the match, and how its viewer shows it; port/match_replay.h)
        }
        if (name.rfind("side_art", 0) == 0 || name.rfind("gadget_", 0) == 0) {
            return Share::Own; // (only pictures or graphs beside the game's: port/side_art.h, port/gadgets.h)
        }
        if (category == "Game" || category == "Board") {
            return Share::Host; // (the Board page's settings: the host's board, its EEPROM, is the match's)
        }
        if (Netplay::PlayersOwn(name)) {
            return Share::Own; // (each player's own, and the other side told of them: Netplay::TheirFeatures)
        }
        if (category == "Display" || category == "Arcade monitor" || category == "Online" || category == "Hit boxes" || category == "Sound" ||
            name == "input_display" || name == "speed_readout") {
            return Share::Own;
        }
        return Share::Off;
    }

    // A match's code as the service keeps it ("K7QM2X"), from what was typed ("k7q-m2x"), or "" if it is not one
    // (an address has a dot or a colon)
    std::string CodeOf(const std::string &text) {
        static const std::string kAlphabet = "23456789ABCDEFGHJKMNPQRSTUVWXYZ"; // (online/src/index.js)
        if (text.find_first_of(".:") != std::string::npos) {
            return "";
        }
        std::string code;
        for (const char c : text) {
            if (c == '-' || c == ' ') {
                continue;
            }
            const char upper = static_cast<char>(toupper(static_cast<unsigned char>(c)));
            if (kAlphabet.find(upper) == std::string::npos) {
                return "";
            }
            code += upper;
        }
        return code.size() == 6 ? code : "";
    }
    // ... as said to the player: "K7Q-M2X"
    std::string Spaced(const std::string &code) {
        return code.size() == 6 ? code.substr(0, 3) + "-" + code.substr(3) : code;
    }

    // The service is asked with the system's curl (as the launcher's updates are fetched: macOS, Windows 10 and
    // later, and Linux have it; Android, through the game's activity), on another thread; the answer's last line is
    // its HTTP status
    std::string CurlProgram() {
#ifdef _WIN32
        char system[MAX_PATH];
        const UINT n = GetSystemDirectoryA(system, MAX_PATH);
        return n > 0 && n < MAX_PATH ? std::string(system) + "\\curl.exe" : "curl.exe";
#else
        std::error_code error;
        return std::filesystem::exists("/usr/bin/curl", error) ? "/usr/bin/curl" : "curl";
#endif
    }

    // A text field of a JSON answer ("" if none), a list of texts, and whether a field is true (the service's
    // answers are small and of known shapes: online/src/index.js)
    std::string JsonText(const std::string &json, const std::string &key) {
        const size_t at = json.find("\"" + key + "\":\"");
        if (at == std::string::npos) {
            return "";
        }
        std::string out;
        for (size_t i = at + key.size() + 4; i < json.size() && json[i] != '"'; i++) {
            if (json[i] == '\\' && i + 1 < json.size()) {
                i++;
            }
            out += json[i];
        }
        return out;
    }
    std::vector<std::string> JsonList(const std::string &json, const std::string &key) {
        std::vector<std::string> out;
        const size_t at = json.find("\"" + key + "\":[");
        if (at == std::string::npos) {
            return out;
        }
        const size_t end = json.find(']', at);
        for (size_t i = json.find('"', at + key.size() + 3); i < end && i != std::string::npos;) {
            const size_t close = json.find('"', i + 1);
            if (close == std::string::npos || close > end) {
                break;
            }
            out.push_back(json.substr(i + 1, close - i - 1));
            i = json.find('"', close + 1);
        }
        return out;
    }
    bool JsonTrue(const std::string &json, const std::string &key) {
        return json.find("\"" + key + "\":true") != std::string::npos;
    }

    // A player's own features as text ("autofire_1=1,"), and back as every feature's value, AllFeatures' order
    std::string OwnText(const std::vector<int> &values) {
        std::string text;
        for (size_t i = 0; i < AllFeatures().size() && i < values.size(); i++) {
            if (Netplay::PlayersOwn(AllFeatures()[i].name) && values[i]) {
                text += AllFeatures()[i].name + "=" + std::to_string(values[i]) + ",";
            }
        }
        return text;
    }
    std::vector<int> OwnValues(const std::string &text) {
        std::vector<int> values(AllFeatures().size(), 0);
        for (size_t at = 0; at < text.size();) {
            const size_t comma = std::min(text.find(',', at), text.size());
            const std::string item = text.substr(at, comma - at);
            const size_t eq = item.find('=');
            if (eq != std::string::npos && Netplay::PlayersOwn(item.substr(0, eq))) {
                const size_t i = FeatureIndex(item.substr(0, eq));
                if (i < values.size()) {
                    values[i] = atoi(item.c_str() + eq + 1);
                }
            }
            at = comma + 1;
        }
        return values;
    }

    // The STUN binding request (RFC 5389): what address and port a server sees this socket's packets come from
    constexpr uint32_t kStunCookie = 0x2112A442;
} // namespace

// The socket

#ifdef _WIN32
using SocketHandle = SOCKET;
#else
using SocketHandle = int;
#define closesocket close
#endif

UdpSocket::~UdpSocket() {
    if (handle != -1) {
        closesocket(static_cast<SocketHandle>(handle));
    }
}

bool UdpSocket::Open(int port, std::string &error) {
#ifdef _WIN32
    static bool started = false;
    if (!started) {
        WSADATA data;
        if (WSAStartup(MAKEWORD(2, 2), &data) != 0) {
            error = "cannot start Windows sockets";
            return false;
        }
        started = true;
    }
#endif
    // (IPv6 with IPv4 too, where the system has it; or IPv4)
    SocketHandle s = socket(AF_INET6, SOCK_DGRAM, IPPROTO_UDP);
    six = true;
    if (s != static_cast<SocketHandle>(-1)) {
        int off = 0;
        setsockopt(s, IPPROTO_IPV6, IPV6_V6ONLY, reinterpret_cast<const char *>(&off), sizeof(off));
        sockaddr_in6 any{};
        any.sin6_family = AF_INET6;
        any.sin6_port = htons(static_cast<uint16_t>(port));
        any.sin6_addr = in6addr_any;
        if (bind(s, reinterpret_cast<sockaddr *>(&any), sizeof(any)) != 0) {
            closesocket(s);
            s = static_cast<SocketHandle>(-1);
        }
    }
    if (s == static_cast<SocketHandle>(-1)) {
        six = false;
        s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
        sockaddr_in any{};
        any.sin_family = AF_INET;
        any.sin_port = htons(static_cast<uint16_t>(port));
        any.sin_addr.s_addr = htonl(INADDR_ANY);
        if (s == static_cast<SocketHandle>(-1) || bind(s, reinterpret_cast<sockaddr *>(&any), sizeof(any)) != 0) {
            error = "cannot use UDP port " + std::to_string(port) + " (is another copy of the game using it?)";
            if (s != static_cast<SocketHandle>(-1)) {
                closesocket(s);
            }
            return false;
        }
    }
#ifdef _WIN32
    u_long nonBlocking = 1;
    ioctlsocket(s, FIONBIO, &nonBlocking);
#else
    fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK);
#endif
    handle = static_cast<intptr_t>(s);
    return true;
}

bool UdpSocket::Resolve(const std::string &host, int port, NetAddress &address, std::string &error, bool fourOnly) {
    addrinfo hints{}, *found = nullptr;
    hints.ai_family = fourOnly ? AF_INET : AF_UNSPEC;
    hints.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(host.c_str(), std::to_string(port).c_str(), &hints, &found) != 0 || !found) {
        error = "cannot find " + host;
        return false;
    }
    // (an IPv4 address as IPv6 sees it, for the socket that is both)
    const addrinfo *use = found;
    if (use->ai_family == AF_INET) {
        sockaddr_in6 mapped{};
        mapped.sin6_family = AF_INET6;
#ifdef SIN6_LEN
        mapped.sin6_len = sizeof(mapped); // (as received addresses have it, so the two compare equal)
#endif
        mapped.sin6_port = reinterpret_cast<const sockaddr_in *>(use->ai_addr)->sin_port;
        mapped.sin6_addr.s6_addr[10] = 0xFF;
        mapped.sin6_addr.s6_addr[11] = 0xFF;
        memcpy(&mapped.sin6_addr.s6_addr[12], &reinterpret_cast<const sockaddr_in *>(use->ai_addr)->sin_addr, 4);
        memcpy(address.storage.data(), &mapped, sizeof(mapped));
        address.length = sizeof(mapped);
        memcpy(address.four.data(), use->ai_addr, sizeof(sockaddr_in));
        address.hasFour = true;
    } else {
        memcpy(address.storage.data(), use->ai_addr, use->ai_addrlen);
        address.length = static_cast<int>(use->ai_addrlen);
    }
    freeaddrinfo(found);
    return true;
}

void UdpSocket::Split(const std::string &text, std::string &host, int &port) {
    host = text;
    const size_t colon = host.rfind(':');
    if (colon != std::string::npos && host.find(':') == colon) { // (ADDRESS:PORT; an IPv6 address alone has several)
        port = atoi(host.c_str() + colon + 1);
        host = host.substr(0, colon);
    } else if (host.size() > 2 && host[0] == '[') { // ([IPv6]:PORT)
        const size_t close = host.find(']');
        if (close != std::string::npos && close + 1 < host.size() && host[close + 1] == ':') {
            port = atoi(host.c_str() + close + 2);
        }
        host = host.substr(1, close == std::string::npos ? std::string::npos : close - 1);
    }
}

int UdpSocket::LocalPort() const {
    sockaddr_storage address{};
    socklen_t length = sizeof(address);
    if (getsockname(static_cast<SocketHandle>(handle), reinterpret_cast<sockaddr *>(&address), &length) != 0) {
        return 0;
    }
    return ntohs(address.ss_family == AF_INET6 ? reinterpret_cast<sockaddr_in6 *>(&address)->sin6_port
                                               : reinterpret_cast<sockaddr_in *>(&address)->sin_port);
}

void UdpSocket::Send(const NetAddress &to, const uint8_t *data, size_t size) {
    const bool asFour = !six && to.hasFour;
    const int sent = static_cast<int>(sendto(static_cast<SocketHandle>(handle), reinterpret_cast<const char *>(data), static_cast<int>(size), 0,
                                             reinterpret_cast<const sockaddr *>(asFour ? to.four.data() : to.storage.data()),
                                             static_cast<socklen_t>(asFour ? sizeof(sockaddr_in) : to.length)));
    if (sent < 0 && !sendRefusedSaid) {
        // (once: the system refusing to send is what a firewall or a broken network looks like from here)
        sendRefusedSaid = true;
#ifdef _WIN32
        fprintf(stderr, "online: %s socket could not send (Windows sockets error %d)\n", name, WSAGetLastError());
#else
        fprintf(stderr, "online: %s socket could not send (%s)\n", name, strerror(errno));
#endif
    }
}

int UdpSocket::Receive(uint8_t *data, size_t size, NetAddress &from) {
    sockaddr_storage address{};
    socklen_t length = sizeof(address);
    const int got = static_cast<int>(recvfrom(static_cast<SocketHandle>(handle), reinterpret_cast<char *>(data), static_cast<int>(size), 0,
                                              reinterpret_cast<sockaddr *>(&address), &length));
    if (got < 0) {
        return -1;
    }
    from = NetAddress{};
    memcpy(from.storage.data(), &address, std::min<size_t>(length, sizeof(from.storage)));
    from.length = static_cast<int>(length);
    return got;
}

// The relay (RelaySocket, turn.h)

namespace {
    // (an address as IPv4, its IP in host order and its port: false for IPv6)
    bool AsFour(const NetAddress &address, uint32_t &ip, int &port) {
        sockaddr_storage stored{};
        memcpy(&stored, address.storage.data(), std::min<size_t>(sizeof(stored), address.storage.size()));
        if (stored.ss_family == AF_INET) {
            const auto *four = reinterpret_cast<const sockaddr_in *>(&stored);
            ip = ntohl(four->sin_addr.s_addr);
            port = ntohs(four->sin_port);
            return true;
        }
        if (stored.ss_family == AF_INET6) {
            const auto *six = reinterpret_cast<const sockaddr_in6 *>(&stored);
            const uint8_t *b = six->sin6_addr.s6_addr;
            static const uint8_t kMapped[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0xFF, 0xFF};
            if (memcmp(b, kMapped, 12) != 0) {
                return false;
            }
            ip = static_cast<uint32_t>(b[12]) << 24 | b[13] << 16 | b[14] << 8 | b[15];
            port = ntohs(six->sin6_port);
            return true;
        }
        return false;
    }
    std::string FourText(uint32_t ip, int port) {
        return portmap::Ip(ip) + ":" + std::to_string(port);
    }
    // (an IPv4 address, as the socket's received addresses have it: UdpSocket::Resolve)
    NetAddress FromFour(uint32_t ip, int port) {
        NetAddress address;
        std::string ignored;
        UdpSocket::Resolve(portmap::Ip(ip), port, address, ignored, true);
        return address;
    }
    bool Among(const std::vector<NetAddress> &list, const NetAddress &address) {
        return std::find(list.begin(), list.end(), address) != list.end();
    }
    bool NetDebug() {
        return getenv("NEOGECOMP_NET_DEBUG") != nullptr;
    }
} // namespace

void RelaySocket::StartRelay(const std::vector<NetAddress> &list, const std::string &name, const std::string &secret, bool onlyRelay) {
    if (list.empty()) {
        return;
    }
    servers = list;
    user = name, password = secret;
    only = onlyRelay;
    std::string error;
    toServer.name = "the relay's";
    if (!toServer.Open(0, error)) {
        fprintf(stderr, "online: no relay: %s\n", error.c_str());
        return;
    }
    server = servers[0];
    next = 1;
    client.Start(user, password, NowMs(), static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    Tick();
}

std::string RelaySocket::RelayAddress() const {
    return client.Ready() ? FourText(client.RelayIp(), client.RelayPort()) : std::string();
}

void RelaySocket::Permit(const NetAddress &peer) {
    uint32_t ip = 0;
    int port = 0;
    if (client.Started() && AsFour(peer, ip, port)) {
        client.Permit(ip);
    }
}

bool RelaySocket::HeardThrough(const NetAddress &peer) const {
    return client.Ready() && Among(relayed, peer);
}

bool RelaySocket::HeardDirectly(const NetAddress &peer) const {
    return Among(direct, peer);
}

bool RelaySocket::Through(const NetAddress &peer) const {
    uint32_t ip = 0;
    int port = 0;
    if (!client.Ready() || peer == server || !AsFour(peer, ip, port) || !client.Reaches(ip)) {
        return false;
    }
    return only || (Among(relayed, peer) && !Among(direct, peer));
}

void RelaySocket::Tick() {
    if (!client.Started()) {
        return;
    }
    // (a server that hasn't answered the allocation in 1.2 seconds, or that failed before giving an address: the next,
    // which may be on a port this network lets through)
    const bool silent = client.Asking() && NowMs() - client.StartedAt() > 1200;
    if ((silent || (client.Failed() && client.RelayPort() == 0)) && next < servers.size()) {
        fprintf(stderr, "online: the relay server %zu of %zu: %s; trying the next\n", next, servers.size(),
                client.Failed() ? client.Why().c_str() : "no answer");
        server = servers[next++];
        client.Start(user, password, NowMs(), static_cast<uint64_t>(std::chrono::steady_clock::now().time_since_epoch().count()));
    }
    for (const auto &message : client.Tick(NowMs())) {
        toServer.Send(server, message.data(), message.size());
    }
    if (client.Failed() && !saidFailed) {
        saidFailed = true;
        fprintf(stderr, "online: the relay stopped: %s\n", client.Why().c_str());
    }
}

void RelaySocket::Send(const NetAddress &to, const uint8_t *data, size_t size) {
    uint32_t ip = 0;
    int port = 0;
    if (Through(to) && AsFour(to, ip, port)) {
        client.Permit(ip); // (its IP let through, for its answers: in `only`, the first packet to it says so)
        const std::vector<uint8_t> wrapped = client.Wrap(ip, port, data, size);
        toServer.Send(server, wrapped.data(), wrapped.size());
        if (NetDebug() && ++wrapsSaid <= 40) {
            fprintf(stderr, "relay: to %s through the relay (%zu bytes)\n", FourText(ip, port).c_str(), size);
        }
        return;
    }
    if (only && client.Ready()) {
        return; // (--net-relay only: nothing directly once the relay is there, as on a network that lets nothing else through)
    }
    if (NetDebug() && client.Started() && ++directSaid <= 40) {
        uint32_t i = 0;
        int p = 0;
        AsFour(to, i, p);
        fprintf(stderr, "relay: to %s directly (ready %d, failed %d)\n", FourText(i, p).c_str(), client.Ready(), client.Failed());
    }
    raw.Send(to, data, size);
}

void RelaySocket::SendRelayed(const NetAddress &to, const uint8_t *data, size_t size) {
    uint32_t ip = 0;
    int port = 0;
    if (!client.Ready() || to == server || !AsFour(to, ip, port) || !client.Reaches(ip)) {
        return;
    }
    client.Permit(ip);
    const std::vector<uint8_t> wrapped = client.Wrap(ip, port, data, size);
    toServer.Send(server, wrapped.data(), wrapped.size());
}

int RelaySocket::Receive(uint8_t *data, size_t size, NetAddress &from) {
    Tick();
    // (the relay's socket first: the TURN server's answers, and the other side's packets it passes on)
    while (client.Started()) {
        const int got = toServer.Receive(data, size, from);
        if (got < 0) {
            break;
        }
        if (!(from == server)) {
            continue; // (only the TURN server sends to it)
        }
        std::vector<uint8_t> payload;
        uint32_t ip = 0;
        int port = 0;
        const turn::Client::Took took = client.Take(data, static_cast<size_t>(got), payload, ip, port, NowMs());
        if (took != turn::Client::Took::Data || payload.size() > size) {
            Tick(); // (a request again, signed, at once)
            continue;
        }
        memcpy(data, payload.data(), payload.size());
        from = FromFour(ip, port);
        if (NetDebug() && ++dataSaid <= 40) {
            fprintf(stderr, "relay: from %s through the relay (%zu bytes)\n", FourText(ip, port).c_str(), payload.size());
        }
        if (!Among(relayed, from) && relayed.size() < 64) {
            relayed.push_back(from);
        }
        return static_cast<int>(payload.size());
    }
    for (;;) {
        const int got = raw.Receive(data, size, from);
        if (got < 0) {
            return got;
        }
        turn::Parsed stun;
        if (only && client.Ready() && !turn::Parse(data, static_cast<size_t>(got), stun)) {
            continue; // (--net-relay only: a packet of the other side's that came directly is not taken)
        }
        if (!Among(direct, from) && direct.size() < 64) {
            direct.push_back(from);
        }
        return got;
    }
}

// The session

void Netplay::Send(const std::vector<uint8_t> &packet) {
    SendTo(peer, packet);
}

void Netplay::SendTo(const NetAddress &to, const std::vector<uint8_t> &packet) {
    if (settings.fakeLoss && static_cast<int>((random = random * 6364136223846793005ull + 1442695040888963407ull) >> 33) % 100 < settings.fakeLoss) {
        return;
    }
    if (settings.fakeLag || settings.fakeJitter) {
        random = random * 6364136223846793005ull + 1442695040888963407ull;
        const int jitter = settings.fakeJitter ? static_cast<int>((random >> 33) % (2 * settings.fakeJitter + 1)) - settings.fakeJitter : 0;
        // (in the order they are due: Pump sends from the front until one is not)
        const uint64_t due = NowMs() + static_cast<uint64_t>(std::max(0, settings.fakeLag + jitter));
        late.insert(std::upper_bound(late.begin(), late.end(), due, [](uint64_t time, const Late &item) { return time < item.due; }),
                    {due, to, packet});
        return;
    }
    socket.Send(to, packet.data(), packet.size());
}

namespace {
    // The features as the match has them: the joining side takes the host's (Share::Host); both turn off the rest
    void Settle(NetGame &game, bool hosting, const std::map<std::string, int> &host) {
        const std::vector<recomp::FeatureInfo> &features = AllFeatures();
        for (size_t i = 0; i < features.size(); i++) {
            switch (Shared(features[i])) {
            case Share::Host:
                if (!hosting) {
                    const auto it = host.find(features[i].name);
                    game.SetFeatureForNow(i, it == host.end() ? 0 : it->second);
                }
                break;
            case Share::Off: game.SetFeatureForNow(i, 0); break;
            default: break;
            }
        }
    }
} // namespace

void Netplay::StartAt(int own, int theirs) {
    // (each side's first frames, before its own delay: none of its controls, on both sides alike)
    delay = std::clamp(own, 0, kMostAhead);
    theirDelay = std::clamp(theirs, 0, kMostAhead);
    localUpTo = static_cast<uint64_t>(delay);
    remoteUpTo = static_cast<uint64_t>(theirDelay);
}

// The welcome for one machine, and the game it begins from, packed: the delay, the features that change play, and the
// game as `raw` has it. A viewer's welcome says more, after the rest (the players' own, in the order they are
// sent): the frame it begins at, the second player's name and own features, and the set's counts as of that frame
void Netplay::MakeWelcome(NetGame &game, const std::vector<uint8_t> &raw, bool forViewer, uint32_t start,
                          const std::array<uint32_t, FirstTo::kSaved> &saved, std::vector<uint8_t> &welcomeOut, std::vector<uint8_t> &packed,
                          size_t &rawSize) {
    Writer welcome(kWelcome);
    welcome.U16(kProtocol);
    welcome.U8(static_cast<uint8_t>(delay));
    // (sides: 1, the host plays player 2, Preferred side; 2, both players wanted the same side, picked at random)
    welcome.U8(static_cast<uint8_t>((hostPlayer ? 1 : 0) | (sidesTied ? 2 : 0)));
    std::string features;
    for (size_t i = 0; i < AllFeatures().size(); i++) {
        if (Shared(AllFeatures()[i]) == Share::Host && game.Feature(i)) {
            features += AllFeatures()[i].name + "=" + std::to_string(game.Feature(i)) + ",";
        }
    }
    welcome.Text(features);
    uLongf size = compressBound(static_cast<uLong>(raw.size()));
    packed.resize(size);
    compress2(packed.data(), &size, raw.data(), static_cast<uLong>(raw.size()), 6);
    packed.resize(size);
    rawSize = raw.size();
    welcome.U32(static_cast<uint32_t>(rawSize));
    welcome.U32(static_cast<uint32_t>(packed.size()));
    welcome.Text(settings.name);
    welcome.Text(OwnFeaturesText(game));
    if (forViewer) {
        welcome.U32(start);
        welcome.Text(theirName);
        welcome.Text(OwnText(theirFeatures));
        for (const uint32_t value : saved) {
            welcome.U32(value);
        }
    }
    welcomeOut = welcome.out;
}

// (hosting) the sides, as the other player's hello said what they want (Preferred side): one who wants a side gets it;
// both wanting the same one, it is picked at random; neither, the host is player 1. Both sides take it from the welcome
void Netplay::GiveSides(int theirs) {
    const int mine = settings.side;
    bool swap = false;
    sidesTied = mine && mine == theirs;
    if (sidesTied) {
        swap = (std::random_device()() & 1) != 0;
    } else if (mine) {
        swap = mine == 2;
    } else if (theirs) {
        swap = theirs == 1;
    }
    hostPlayer = swap ? 1 : 0;
    local = hostPlayer;
    remote = 1 - local;
    if (mine || theirs) {
        fprintf(stderr, "online: sides by preference (the host's %d, the other's %d; 0 none)%s: the host is player %d\n", mine, theirs,
                sidesTied ? ", the same: picked at random" : "", hostPlayer + 1);
    }
}

// The welcome for the one who has come: the game as it is now (the board's reset, with the host's EEPROM: its board
// settings)
void Netplay::Welcome(NetGame &game) {
    std::vector<uint8_t> raw;
    game.KeepState(raw);
    MakeWelcome(game, raw, false, 0, {}, greeting, state, stateSize);
    chunks = static_cast<uint32_t>((state.size() + kChunk - 1) / kChunk);
    fprintf(stderr, "online: the game as the match begins: %zu bytes, %zu compressed\n", stateSize, state.size());
}

bool Netplay::Begin(NetGame &game, std::string &error) {
    if (!socket.Open(settings.hosting ? settings.port : 0, error)) {
        return false;
    }
    local = settings.hosting || settings.watching ? 0 : 1; // (a viewer plays neither: it runs the host's side's as the first's)
    remote = 1 - local; // (the host gives the sides when the other player has said hello: GiveSides; a joiner's come in the welcome)
    if (const size_t side = FeatureIndex("online_side"); side < AllFeatures().size()) {
        settings.side = std::clamp(game.Feature(side), 0, 2); // (this player's own: Preferred side)
    }
    build = game.Build();
    gameId = game.GameId();
    gameTitle = game.Title();
    frameSeconds = game.FrameSeconds();
    mostAhead = std::clamp(game.MostAhead(), 1, kMostAhead);
    countsSets = game.CountsSets();
    fprintf(stderr, "online: %s %s, protocol %d, game signature %08x\n", gameId.c_str(), RECOMP_VERSION, kProtocol, build);
    fprintf(stderr, "online: the game's UDP socket: port %d, %s\n", socket.LocalPort(), socket.Six() ? "IPv6 with IPv4" : "IPv4");
    began = NowMs();
    if (settings.hosting) {
        StartAt(settings.delay, settings.delay); // (theirs as their hello says it)
        if (!settings.solo) {
            Settle(game, true, {}); // (solo: when someone comes)
        }
        waiting = "Waiting for the other player (UDP port " + std::to_string(settings.port) + ")";
    } else {
        Writer hello(kHello);
        hello.U16(kProtocol);
        hello.Text(gameId);
        hello.U32(build);
        hello.Text(RECOMP_VERSION);
        hello.Text(settings.name);
        hello.Text(OwnFeaturesText(game));
        hello.U8(static_cast<uint8_t>(std::clamp(settings.delay, 0, kMostAhead))); // (this side's own input delay)
        hello.U8(static_cast<uint8_t>(std::clamp(settings.side, 0, 2)));            // (the side this player wants: 0 none, 1 player 1, 2 player 2)
        greeting = hello.out;
        if (settings.watching) {
            // (a viewer's hello has its token: the service's, when a code was given, and made here for an address)
            random = random * 6364136223846793005ull + 1442695040888963407ull + NowMs();
            watchToken = std::to_string(NowMs()) + "-" + std::to_string(random >> 20);
            WatchHello();
        }
        // A match's code (K7Q-M2X: six letters and digits), or the host's address
        joinCode = CodeOf(settings.address);
        if (!joinCode.empty()) {
            if (settings.service == "off" || settings.service.empty()) {
                error = "Joining by a code needs the online service, which --net-service off turned off.";
                return false;
            }
            intro = Intro::Stun;
            waiting = settings.watching ? "Watching match " + Spaced(joinCode) : "Joining match " + Spaced(joinCode);
        } else {
            std::string host;
            int hostPort = settings.port;
            UdpSocket::Split(settings.address, host, hostPort);
            if (!UdpSocket::Resolve(host, hostPort, peer, error)) {
                return false;
            }
            candidates = {peer};
            joinPort = hostPort;
            // (an address typed: no introduction, so no relay or router's forward here: the host's address is tried)
            waiting = (settings.watching ? "Watching " : "Joining ") + host + " (UDP port " + std::to_string(hostPort) + ")";
        }
    }
    if (settings.hosting && settings.service != "off" && !settings.service.empty()) {
        intro = Intro::Stun;
    }
    if (intro == Intro::Stun) {
        // (the STUN servers' addresses looked up on another thread: a name can take a while, or fail, offline)
        stunLookup = std::async(std::launch::async, [] {
            std::vector<NetAddress> found;
            for (const auto &[host, port] : {std::pair<const char *, int>{"stun.cloudflare.com", 3478}, {"stun.l.google.com", 19302}}) {
                NetAddress address;
                std::string ignored;
                // (IPv4: the address a router changes, which the other side must be told)
                if (UdpSocket::Resolve(host, port, address, ignored, true)) {
                    found.push_back(address);
                }
            }
            return found;
        });
        stunBegan = NowMs();
        if (settings.forward && settings.relay != 1) {
            // (the router asked to forward a port to the game's, on another thread: up to 2.8 seconds)
            forwardLookup = std::async(std::launch::async, [port = socket.LocalPort()] { return portmap::Open(port, 2800); });
        } else if (!settings.forward) {
            fprintf(stderr, "online: no forward from the router: --net-forward off\n");
        }
    }
    fprintf(stderr, "online: %s\n", waiting.c_str());
    return true;
}

namespace {
    // The service asked (method, its path after the service's address, a JSON body or none): the status (0: no
    // answer) and the body, with curl, which is started with no window of its own
    std::pair<int, std::string> Http(const std::string &method, const std::string &url, const std::string &body) {
        std::vector<std::string> args = {CurlProgram(), "-sS", "--max-time", "10", "-X", method, "-H", "content-type: application/json",
                                         "-w", "\n%{http_code}"};
        if (!body.empty()) {
            args.push_back("--data-binary");
            args.push_back(body);
        }
        args.push_back(url);
#if defined(__ANDROID__)
        // (Android has no curl to start: the game's activity makes the request, as the launcher's are made there:
        // recomp-common's run_program, GameActivity.curl)
        std::string text;
        const int exitCode = launcher::run_program(launcher::curl_program(), std::vector<std::string>(args.begin() + 1, args.end()), &text);
#elif defined(__OHOS__)
        // (HarmonyOS: no curl program to start: online play is off in this build; a later one can use @ohos.net.http
        // through a small NAPI bridge)
        (void)args;
        std::string text;
        int exitCode = -1;
        return {0, ""};
#elif defined(_WIN32)
        // (Windows: curl, a console program, started with no console window; its output through a pipe)
        std::string command;
        for (const std::string &arg : args) {
            std::string quoted = "\"";
            for (size_t i = 0; i < arg.size(); i++) {
                size_t slashes = 0;
                while (i < arg.size() && arg[i] == '\\') {
                    slashes++, i++;
                }
                if (i == arg.size()) {
                    quoted.append(slashes * 2, '\\');
                    break;
                }
                quoted.append(arg[i] == '"' ? slashes * 2 + 1 : slashes, '\\');
                quoted += arg[i];
            }
            command += (command.empty() ? "" : " ") + quoted + "\"";
        }
        SECURITY_ATTRIBUTES inherit{sizeof(inherit), nullptr, TRUE};
        HANDLE readEnd = nullptr, writeEnd = nullptr;
        if (!CreatePipe(&readEnd, &writeEnd, &inherit, 0)) {
            return {0, ""};
        }
        SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);
        STARTUPINFOA startup{};
        startup.cb = sizeof(startup);
        startup.dwFlags = STARTF_USESTDHANDLES;
        startup.hStdOutput = writeEnd;
        startup.hStdError = nullptr;
        startup.hStdInput = nullptr;
        PROCESS_INFORMATION info{};
        std::vector<char> commandLine(command.begin(), command.end());
        commandLine.push_back('\0');
        const bool started = CreateProcessA(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr, nullptr, &startup, &info);
        CloseHandle(writeEnd);
        std::string text;
        int exitCode = -1;
        if (started) {
            char buffer[4096];
            DWORD got = 0;
            while (ReadFile(readEnd, buffer, sizeof(buffer), &got, nullptr) && got > 0) {
                text.append(buffer, got);
            }
            WaitForSingleObject(info.hProcess, INFINITE);
            DWORD code = 0;
            GetExitCodeProcess(info.hProcess, &code);
            exitCode = static_cast<int>(code);
            CloseHandle(info.hProcess);
            CloseHandle(info.hThread);
        }
        CloseHandle(readEnd);
#else
        std::vector<const char *> argv;
        for (const std::string &arg : args) {
            argv.push_back(arg.c_str());
        }
        argv.push_back(nullptr);
        const SDL_PropertiesID properties = SDL_CreateProperties();
        SDL_SetPointerProperty(properties, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, argv.data());
        SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDOUT_NUMBER, SDL_PROCESS_STDIO_APP);
        SDL_SetNumberProperty(properties, SDL_PROP_PROCESS_CREATE_STDERR_NUMBER, SDL_PROCESS_STDIO_NULL);
        SDL_Process *process = SDL_CreateProcessWithProperties(properties);
        SDL_DestroyProperties(properties);
        if (!process) {
            return {0, ""};
        }
        size_t size = 0;
        int exitCode = 0;
        char *out = static_cast<char *>(SDL_ReadProcess(process, &size, &exitCode));
        SDL_DestroyProcess(process);
        std::string text = out ? std::string(out, size) : "";
        SDL_free(out);
#endif
        if (getenv("NEOGECOMP_NET_DEBUG")) {
            fprintf(stderr, "online: %s %s: curl %d: %s\n", method.c_str(), url.c_str(), exitCode, text.c_str());
        }
        const size_t line = text.rfind('\n');
        if (exitCode != 0 || line == std::string::npos) {
            return {0, ""};
        }
        return {atoi(text.c_str() + line + 1), text.substr(0, line)};
    }
} // namespace

namespace {
    // The addresses the other side said, by kind, for the log (not the addresses: a log is shared): "3 of the host's
    // addresses (1 on the internet, 2 on a home network)"
    std::string Kinds(const std::vector<NetAddress> &list, const char *whose) {
        size_t open = 0, home = 0;
        for (const NetAddress &address : list) {
            uint32_t ip = 0;
            int port = 0;
            const bool four = AsFour(address, ip, port);
            (four && portmap::Private(ip) ? home : open)++;
        }
        return std::to_string(list.size()) + " of " + whose + " address" + (list.size() == 1 ? "" : "es") + " (" + std::to_string(open) +
               " on the internet, " + std::to_string(home) + " on a home network)";
    }
} // namespace

std::string Netplay::Addresses() const {
    // (where the internet saw this socket, the router's forward, the relay's, and its address on each of this machine's
    // networks)
    std::vector<std::string> list;
    const std::string relayed = socket.RelayAddress();
    if (settings.relay == 1 && !relayed.empty()) {
        return "[\"" + relayed + "\"]"; // (--net-relay only: the relay's alone)
    }
    if (!seenAs.empty()) {
        list.push_back(seenAs);
    }
    if (forward.ok && forward.external != seenAs) {
        list.push_back(forward.external); // (the router's forward: reached directly, whatever the router lets in)
    }
    if (!relayed.empty()) {
        list.push_back(relayed); // (the relay's: the other side's packets to it come here through the relay)
    }
    for (const launcher::LocalAddress &here : launcher::local_addresses()) {
        list.push_back(here.address + ":" + std::to_string(socket.LocalPort()));
    }
    std::string json = "[";
    for (size_t i = 0; i < list.size() && i < 8; i++) {
        json += (i ? ",\"" : "\"") + list[i] + "\"";
    }
    return json + "]";
}

bool Netplay::TakeStun(const uint8_t *data, int size, const NetAddress &from) {
    // A binding success (0x0101) for our request: its XOR-MAPPED-ADDRESS (0x0020), IPv4
    if (size < 20 || data[0] != 0x01 || data[1] != 0x01 || memcmp(data + 8, stunId.data(), 12) != 0) {
        return false;
    }
    for (int at = 20; at + 4 <= size;) {
        const int type = data[at] << 8 | data[at + 1], length = data[at + 2] << 8 | data[at + 3];
        if (type == 0x0020 && length >= 8 && at + 12 <= size && data[at + 5] == 0x01) {
            const int port = (data[at + 6] << 8 | data[at + 7]) ^ (kStunCookie >> 16);
            const uint32_t ip = (static_cast<uint32_t>(data[at + 8]) << 24 | data[at + 9] << 16 | data[at + 10] << 8 | data[at + 11]) ^ kStunCookie;
            const std::string seen = std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 0xFF) + "." + std::to_string((ip >> 8) & 0xFF) + "." +
                     std::to_string(ip & 0xFF) + ":" + std::to_string(port);
            if (seenAs.empty()) {
                seenAs = seen;
                seenBy = from;
                stunFirst = NowMs();
                moved = keeping; // (no server answered before the code was asked for: told now)
            } else if (keeping && from == seenBy && seen != seenAs) {
                fprintf(stderr, "online: the internet sees this machine at %s now (it was %s)\n", seen.c_str(), seenAs.c_str());
                seenAs = seen;
                moved = strict != 1; // (a strict router's is no use to the other side, whichever it is)
            }
            // (which server said it: with two answers, whether they saw the same address)
            stunSeen.resize(stunServers.size());
            for (size_t n = 0; n < stunServers.size(); ++n) {
                if (stunServers[n] == from) {
                    stunSeen[n] = seen;
                }
            }
            if (strict < 0 && stunSeen.size() >= 2 && !stunSeen[0].empty() && !stunSeen[1].empty()) {
                strict = stunSeen[0] != stunSeen[1];
                fprintf(stderr, "online: the network %s (STUN: %s, %s)\n",
                        strict ? "looks strict: each server saw another port, so direct connections may fail (the router's forward "
                                 "or the relay will be needed)"
                               : "keeps one address",
                        stunSeen[0].c_str(), stunSeen[1].c_str());
            }
            return true;
        }
        at += 4 + ((length + 3) & ~3);
    }
    return true;
}

void Netplay::AskStun(uint64_t now) {
    // (a binding request: a type, no length, the cookie and a transaction id of our own)
    for (uint8_t &b : stunId) {
        b = static_cast<uint8_t>((random = random * 6364136223846793005ull + 1442695040888963407ull) >> 56);
    }
    std::vector<uint8_t> request = {0x00, 0x01, 0x00, 0x00, 0x21, 0x12, 0xA4, 0x42};
    request.insert(request.end(), stunId.begin(), stunId.end());
    for (const NetAddress &server : stunServers) {
        socket.Send(server, request.data(), request.size());
    }
    stunSent = now;
}

void Netplay::KeepOpen(uint64_t now) {
    if (!stunServers.empty() && now - stunSent > 15000) {
        keeping = true;
        AskStun(now);
    }
}

void Netplay::Renew() {
    moved = false;
    settings.renewCode = code.substr(0, 3) + code.substr(4);
    settings.renewSecret = secret;
    intro = Intro::Stun;
}

void Netplay::Punched(const NetAddress &from) {
    if (joinCode.empty() || welcomed || learned >= 8 || std::find(candidates.begin(), candidates.end(), from) != candidates.end()) {
        return;
    }
    learned++;
    candidates.push_back(from);
    socket.Permit(from);
    SendTo(from, greeting);
    fprintf(stderr, "online: the host was heard from another address than it told: trying that too\n");
}

// A step of the introduction (see Intro); false and `error` when joining by a code cannot go on
bool Netplay::Introduce(uint64_t now, std::string &error) {
    const std::string service = settings.service;
    const auto ask = [&](const std::string &method, const std::string &path, const std::string &body) {
        askedAt = now;
        asking = std::async(std::launch::async, [method, url = service + path, body] {
            const auto [status, text] = Http(method, url, body);
            return HttpAnswer{status, text};
        });
    };
    const auto answered = [&] { return asking.valid() && asking.wait_for(std::chrono::seconds(0)) == std::future_status::ready; };
    const std::string about = "\"game\":\"" + gameId + "\",\"title\":\"" + gameTitle + "\",\"version\":\"" RECOMP_VERSION "\",\"protocol\":" +
                              std::to_string(Netplay::kLobbyProtocol) +
                              ",\"build\":\"" + std::to_string(build) + "\"";
    if (getenv("NEOGECOMP_NET_DEBUG")) {
        static int last = -1;
        if (last != static_cast<int>(intro)) {
            fprintf(stderr, "online: intro %d, stun servers %zu, seen as '%s'\n", static_cast<int>(intro), stunServers.size(), seenAs.c_str());
            last = static_cast<int>(intro);
        }
    }
    switch (intro) {
    case Intro::Off: return true;
    case Intro::Done:
        if (settings.hosting && !found && !code.empty()) {
            KeepOpen(now);
            if (now - joinedAt > 30000) {
                // (they joined by the code but never came, or went: the service has room for someone again)
                fprintf(stderr, "online: the player who joined did not come: the code is open again\n");
                Renew();
            }
        }
        return true;
    case Intro::Stun:
        if (!relayAsked && settings.relay >= 0) { // (a spectator's too: on a strict network the host reaches it only through one)
            // (the relay's server and credentials, on another thread: from the service, or NEOGECOMP_NET_RELAY's)
            relayAsked = true;
            relayAskedAt = now;
            relayLookup = std::async(std::launch::async, [url = service + "/v1/relay?game=" + gameId] {
                RelayGrant grant;
                const char *fixed = getenv("NEOGECOMP_NET_RELAY");
                if (fixed && *fixed) {
                    // ("HOST:PORT USER PASSWORD", or "HOST:PORT,HOST:PORT USER PASSWORD")
                    std::string words[3];
                    size_t at = 0;
                    const std::string text = fixed;
                    for (std::string &word : words) {
                        const size_t start = text.find_first_not_of(' ', at);
                        if (start == std::string::npos) {
                            break;
                        }
                        at = std::min(text.find(' ', start), text.size());
                        word = text.substr(start, at - start);
                    }
                    grant.where = words[0], grant.user = words[1], grant.password = words[2];
                } else {
                    const auto [status, body] = Http("GET", url, "");
                    if (status != 200) {
                        grant.why = status ? "the online service has no relay (" + std::to_string(status) + ")"
                                           : "the online service did not answer about the relay";
                        return grant;
                    }
                    // (every server: "servers", the UDP ports to try in turn; "server" alone from an older service)
                    for (const std::string &one : JsonList(body, "servers")) {
                        grant.where += (grant.where.empty() ? "" : ",") + one;
                    }
                    if (grant.where.empty()) {
                        grant.where = JsonText(body, "server");
                    }
                    grant.user = JsonText(body, "username");
                    grant.password = JsonText(body, "credential");
                }
                for (size_t at = 0; at <= grant.where.size() && grant.servers.size() < 4;) {
                    const size_t end = std::min(grant.where.find(',', at), grant.where.size());
                    std::string host, error;
                    int port = 3478;
                    UdpSocket::Split(grant.where.substr(at, end - at), host, port);
                    NetAddress server;
                    if (!host.empty() && UdpSocket::Resolve(host, port, server, error, true)) {
                        grant.servers.push_back(server);
                    }
                    at = end + 1;
                }
                grant.ok = !grant.servers.empty() && !grant.user.empty();
                if (!grant.ok) {
                    grant.why = "the relay's server was not found (" + grant.where + ")";
                }
                return grant;
            });
        } else if (!relayAsked) {
            relayAsked = true;
            if (!settings.watching) {
                fprintf(stderr, "online: no relay: --net-relay off\n");
            }
        }
        if (stunServers.empty() && stunLookup.valid() && stunLookup.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            stunServers = stunLookup.get();
        }
        // (until the first answer, and a moment more for the other server's, to know whether the network is strict)
        if ((seenAs.empty() || (strict < 0 && now - stunFirst < 500)) && now - stunBegan < 3000) {
            if (!stunServers.empty() && now - stunSent > 400) {
                AskStun(now);
            }
            return true;
        }
        if (!stunSaid) {
            // (the check over without its verdict: said too, so a log shows why there is none)
            stunSaid = true;
            size_t heard = 0;
            for (const std::string &seen : stunSeen) {
                heard += !seen.empty();
            }
            if (stunServers.empty()) {
                fprintf(stderr, "online: network check: the STUN servers' names were not found (no DNS?)\n");
            } else if (strict < 0) {
                fprintf(stderr, "online: network check: %zu of %zu STUN servers answered in 3 seconds%s%s%s\n", heard, stunServers.size(),
                        seenAs.empty() ? "" : " (seen as ", seenAs.c_str(), seenAs.empty() ? "" : ")");
                if (!heard) {
                    fprintf(stderr, "online: network check: no UDP answer came back: a firewall (Windows: \"Allow an app through "
                                    "firewall\") or the network may be stopping this game's UDP\n");
                }
            }
        }
        // (the router's forward: as long as it takes, up to 3 seconds from the start (portmap::Open's own time))
        if (forwardLookup.valid() && !forwardTold) {
            if (forwardLookup.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                forwardTold = true;
                forward = forwardLookup.get();
                if (!forward.ok && forward.made && forward.external.empty() && !seenAs.empty()) {
                    // (a router that made the forward but doesn't say its own address: the one the STUN servers saw,
                    // which is the router's, as long as it is the internet's)
                    const std::string ip = seenAs.substr(0, seenAs.rfind(':'));
                    if (!portmap::Private(portmap::ParseIp(ip))) {
                        forward.external = ip + ":" + std::to_string(forward.externalPort);
                        forward.ok = true;
                        forward.how += " (its address outside as the STUN servers saw it)";
                    }
                }
                if (forward.ok) {
                    fprintf(stderr, "online: the router forwards a port: %s at %s, %s to this machine's UDP port %d\n", forward.how.c_str(),
                            forward.router.c_str(), forward.external.c_str(), forward.localPort);
                } else {
                    fprintf(stderr, "online: no forward from the router: %s\n", forward.why.c_str());
                }
            } else if (now - stunBegan < 3000) {
                return true;
            } else {
                forwardTold = true; // (taken when it comes, by ~Netplay, to take the forward away)
                fprintf(stderr, "online: no forward from the router: no answer in time\n");
            }
        }
        // (the relay: its server, then an address there, for a moment (3 seconds from the start for the server, 4 more
        // for the address: 1.2 at each of its servers that doesn't answer), or the match goes on without)
        if (relayLookup.valid() && !relayTold) {
            if (relayLookup.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
                relayTold = true;
                const RelayGrant grant = relayLookup.get();
                if (grant.ok) {
                    socket.StartRelay(grant.servers, grant.user, grant.password, settings.relay == 1);
                    relayStartedAt = now;
                } else {
                    fprintf(stderr, "online: no relay: %s\n", grant.why.c_str());
                }
            } else if (now - relayAskedAt < 3000) {
                return true;
            } else {
                relayTold = true; // (the answer, when it comes, is not waited for)
                fprintf(stderr, "online: no relay: the online service did not answer about it in time\n");
            }
        }
        if (socket.RelayStarted() && !socket.RelayReady() && !socket.RelayFailed() && now - relayStartedAt < 4000) {
            return true; // (its server's answers are read with the rest: Waiting)
        }
        if (socket.RelayStarted() && relayStartedAt) {
            relayStartedAt = 0; // (said once)
            if (socket.RelayReady()) {
                fprintf(stderr, "online: relay address %s%s\n", socket.RelayAddress().c_str(),
                        settings.relay == 1 ? " (every packet through it)" : " (the last resort, if no direct way works)");
            } else {
                fprintf(stderr, "online: no relay: %s\n", socket.RelayFailed() ? socket.RelayWhy().c_str() : "no address in time");
            }
        }
        // (with where the internet sees us, or without: then only the addresses of this machine's networks)
        if (settings.hosting) {
            const std::string again = settings.renewCode.empty() ? ""
                                      : "\"code\":\"" + settings.renewCode + "\",\"secret\":\"" + settings.renewSecret + "\",";
            std::string listed;
            if (settings.listed || !settings.invite.empty()) {
                // (the name, as JSON text: quotes and backslashes escaped, control characters left out)
                std::string name;
                for (const char c : settings.name) {
                    if (c == '"' || c == '\\') {
                        name += '\\';
                    }
                    if (static_cast<unsigned char>(c) >= 0x20) {
                        name += c;
                    }
                }
                listed = std::string(settings.listed ? ",\"listed\":true" : "") + ",\"name\":\"" + name + "\"";
            }
            // (a player invited from the waiting room: ids, hex digits)
            if (!settings.invite.empty()) {
                listed += ",\"invite\":\"" + settings.invite + "\",\"from\":\"" + settings.from + "\"";
                // (the match's set, for the invitation to say: "Casual", "FT3"... letters and digits only)
                if (!settings.set.empty() && settings.set.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 ") == std::string::npos) {
                    listed += ",\"set\":\"" + settings.set + "\"";
                }
            }
            ask("POST", "/v1/host", "{" + again + about + listed + (settings.spectators ? ",\"spectators\":true" : "") + ",\"addresses\":" + Addresses() + "}");
        } else {
            ask("POST", std::string(settings.watching ? "/v1/watch/" : "/v1/join/") + joinCode, "{" + about + ",\"addresses\":" + Addresses() + "}");
        }
        intro = Intro::Asking;
        return true;
    case Intro::Asking: {
        if (!answered()) {
            return true;
        }
        const HttpAnswer answer = asking.get();
        if (settings.hosting) {
            if (answer.status == 200 && !JsonText(answer.body, "code").empty()) {
                code = Spaced(JsonText(answer.body, "code"));
                secret = JsonText(answer.body, "secret");
                waiting = "Waiting for the other player"; // (the code said under it, and the lobby: Port::Tick)
                fprintf(stderr, "online: the match's code is %s%s\n", code.c_str(), seenAs.empty() ? "" : (" (seen at " + seenAs + ")").c_str());
                codeAt = now;
                intro = Intro::Polling;
            } else if (!code.empty()) {
                // (the code asked for again, the network down for a moment, say: tried again after the next question)
                fprintf(stderr, "online: the code not renewed yet: the online service did not answer (%d)\n", answer.status);
                moved = true;
                intro = Intro::Polling;
            } else {
                fprintf(stderr, "online: no code: the online service did not answer (%d)\n", answer.status);
                intro = Intro::Off; // (the host's address still works)
            }
            return true;
        }
        if (answer.status == 200) {
            if (settings.watching) {
                watchToken = JsonText(answer.body, "token"); // (the service's: the host is told it, and lets this viewer in by it)
            }
            for (const std::string &text : JsonList(answer.body, "addresses")) {
                std::string host;
                int port = 0;
                NetAddress address;
                std::string ignored;
                UdpSocket::Split(text, host, port);
                if (port && UdpSocket::Resolve(host, port, address, ignored)) {
                    candidates.push_back(address);
                    socket.Permit(address); // (its IP let through the relay, when there is one)
                }
            }
            if (candidates.empty() || (settings.watching && watchToken.empty())) {
                error = "The host of that match can't be reached.";
                return false;
            }
            if (settings.watching) {
                WatchHello();
            }
            fprintf(stderr, "online: %s %s: trying %s\n", settings.watching ? "watching match" : "match", Spaced(joinCode).c_str(),
                    Kinds(candidates, "the host's").c_str());
            began = now; // (30 seconds from here to hear from the host)
            intro = Intro::Done;
            return true;
        }
        error = answer.status == 404   ? "There's no match with the code " + Spaced(joinCode) + " (codes last 30 minutes)."
                : answer.status == 409 || answer.status == 429 ? JsonText(answer.body, "error")
                                       : "Couldn't reach the online service (is this machine on the internet?).";
        return false;
    }
    case Intro::Polling: {
        KeepOpen(now);
        // (hosting: asked until someone has joined, every 2 seconds, then 5 after two minutes and 10 after ten, the
        // most the joiner's 30 seconds of waiting allow; then their addresses are sent to)
        if (asking.valid()) {
            if (!answered()) {
                return true;
            }
            const HttpAnswer answer = asking.get();
            if (answer.status == 200 && JsonTrue(answer.body, "joined")) {
                candidates.clear(); // (an earlier one's, who never came)
                joinedAt = now;
                for (const std::string &text : JsonList(answer.body, "addresses")) {
                    std::string host;
                    int port = 0;
                    NetAddress address;
                    std::string ignored;
                    UdpSocket::Split(text, host, port);
                    if (port && UdpSocket::Resolve(host, port, address, ignored)) {
                        candidates.push_back(address);
                        socket.Permit(address); // (its IP let through the relay, when there is one)
                    }
                }
                candidatesAt = now;
                fprintf(stderr, "online: someone joined by the code: trying %s\n", Kinds(candidates, "their").c_str());
                intro = Intro::Done;
                return true;
            }
            if (answer.status == 200 && invitation.empty()) {
                invitation = JsonText(answer.body, "invite");
                if (invitation == "crossed") {
                    crossed = JsonText(answer.body, "join");
                    fprintf(stderr, "online: %s had invited this player too: joining their match %s instead\n",
                            settings.inviteName.empty() ? "the invited player" : Printable(settings.inviteName, kNameMost).c_str(), crossed.c_str());
                }
            }
            if (answer.status == 404) {
                // (the code has run out (30 minutes): the same one had again, for whoever was given it, and asked on)
                fprintf(stderr, "online: the code ran out: asking for it again\n");
                Renew();
                return true;
            }
            if (answer.status == 200 && moved && !found) {
                Renew(); // (this machine's address changed, and nobody has joined: the service told, with the same code)
                return true;
            }
        }
        const uint64_t waited = now - codeAt;
        if (now - askedAt > (waited < 120000 || moved ? 2000u : waited < 600000 ? 5000u : 10000u)) {
            ask("GET", "/v1/host/" + code.substr(0, 3) + code.substr(4) + "?secret=" + secret, "");
        }
        return true;
    }
    }
    return true;
}

int Netplay::Waiting(NetGame &game, std::string &error) {
    Pump();
    uint8_t packet[2048];
    NetAddress from;
    const uint64_t now = NowMs();
    if (!Introduce(now, error)) {
        return -1;
    }
    if (settings.hosting) {
        int got;
        while ((got = socket.Receive(packet, sizeof(packet), from)) >= 0) {
            if (TakeStun(packet, got, from) || got < 5 || memcmp(packet, kMagic, 4)) {
                continue;
            }
            Reader in(packet, static_cast<size_t>(got));
            if (packet[4] == kHello && (!found || from == peer)) {
                const uint16_t protocol = in.U16();
                const std::string theirGame = in.Text();
                const uint32_t theirs = in.U32();
                const std::string version = in.Text();
                const std::string name = in.Text();
                const std::string theirOwn = in.Text();
                const int delayAsked = in.U8(); // (their own input delay)
                const int sideAsked = in.U8();  // (the side they want)
                std::string why;
                if (protocol == kProtocol && version != RECOMP_VERSION) {
                    why = "The other player has version " + version + " and this one " RECOMP_VERSION ": both need the same version.";
                } else if (protocol != kProtocol) {
                    why = "The two copies of the game are different versions: update both.";
                } else if (theirGame != gameId) {
                    why = "The other player started " + theirGame + ", this side " + gameId + ".";
                } else if (theirs != build) {
                    why = "The two copies of the game are different builds: use the same release on both.";
                }
                if (!why.empty()) {
                    Writer refuse(kRefuse);
                    refuse.Text(why);
                    socket.Send(from, refuse.out.data(), refuse.out.size());
                    fprintf(stderr, "online: turned away a player: %s\n", why.c_str());
                    continue;
                }
                if (!found) {
                    if (settings.solo) {
                        // (the player's own game until now: the match from the board's reset, with the match's features)
                        game.MatchComing();
                        Settle(game, true, {});
                    }
                    peer = from;
                    found = true;
                    theirName = name;
                    TakeTheirFeatures(theirOwn);
                    StartAt(delay, in.ok ? delayAsked : delay);
                    GiveSides(in.ok && sideAsked >= 0 && sideAsked <= 2 ? sideAsked : 0);
                    chunksHad = 0;
                    Welcome(game);
                    fprintf(stderr, "online: the other player is here (heard %s)\n",
                            socket.HeardThrough(from) ? "through this side's relay" : "directly");
                }
                lastHeard = now;
                Send(greeting);
                sent = now;
            } else if (found && from == peer && packet[4] == kControls) {
                Take(packet, static_cast<size_t>(got)); // (they have the welcome: the match is on)
                break;
            } else if (found && from == peer && packet[4] == kPieceAck) {
                chunksHad = std::max(chunksHad, in.U32());
                lastHeard = now;
            } else if (found && from == peer && packet[4] == kBye) {
                found = false; // (they left before it began)
                chunksHad = 0;
            }
        }
        if (got >= 0) {
            lastHeard = now;
            BeginSet(game);
            fprintf(stderr, "online: the match is on: you are player %d (%d frame%s of delay, the other player %d)\n", local + 1, delay,
                    delay == 1 ? "" : "s", theirDelay);
            SayReached();
            return 1;
        }
        if (found && now - lastHeard > 5000) {
            // (they went quiet before it began: waited for again, and the game, if it is played meanwhile, goes on)
            fprintf(stderr, "online: the other player went quiet before the match began\n");
            found = false;
            chunksHad = 0;
        }
        if (found && now - sent > 250 && chunksHad == 0) {
            Send(greeting);
            sent = now;
        }
        // (the state, in pieces: those the other side hasn't said it has, a window at a time, again until it has them)
        if (found && chunksHad < chunks && now - chunkSent > 40) {
            for (uint32_t n = chunksHad; n < chunks && n < chunksHad + 32; n++) {
                Writer piece(kPiece);
                piece.U32(n);
                const size_t at = static_cast<size_t>(n) * kChunk;
                piece.Bytes(state.data() + at, std::min(kChunk, state.size() - at));
                Send(piece.out);
            }
            chunkSent = now;
        }
        // (someone joined by the code: packets their way, which open this side's router to their hello)
        if (!found && !candidates.empty() && now - punchedAt > 250) {
            Writer punch(kPunch);
            for (const NetAddress &to : candidates) {
                SendTo(to, punch.out);
                // (nobody yet after a while: from the relay's address too, for two networks that let only the relay's
                // packets through. The joining side hears it through its own relay, and answers that way)
                if (now - candidatesAt > kRelayAfter) {
                    socket.SendRelayed(to, punch.out.data(), punch.out.size());
                }
            }
            punchedAt = now;
        }
        return 0;
    }
    // Joining: the hello every quarter second to each of the host's addresses until the welcome comes (for 30 seconds)
    if (intro != Intro::Off && intro != Intro::Done) {
        int got;
        while ((got = socket.Receive(packet, sizeof(packet), from)) >= 0) {
            TakeStun(packet, got, from);
        }
        return 0;
    }
    if (!welcomed && now - began > 30000) {
        fprintf(stderr, "online: nothing came from %s in 30 seconds%s\n", Kinds(candidates, "the host's").c_str(),
                socket.RelayReady() ? ", nor through this side's relay" : "");
        error = joinCode.empty()
                    ? "The host did not answer. Is it waiting, and can this machine reach it on UDP port " + std::to_string(joinPort) + "?"
                    : "The host of match " + Spaced(joinCode) + " did not answer over UDP. Check that the host is still waiting." +
                          (strict == 1 ? std::string("\n\nThis network looks strict: its router gives each place it sends to a port of its own (a "
                                                     "symmetric or carrier-grade NAT), so most direct connections can't be made from it. Try "
                                                     "another network, such as a phone's hotspot.")
                           : strict == 0 ? std::string("\n\nThis network looks fine for online play, so the host's network may be the one blocking it.")
                                         : std::string());
        return -1;
    }
    if (welcomed && now - lastHeard > 10000) {
        error = "Lost the connection to the host.";
        return -1;
    }
    if (now - sent > (welcomed ? 100 : 250)) {
        if (welcomed) {
            Writer ack(settings.watching ? kWatchAck : kPieceAck);
            if (settings.watching) {
                ack.Text(watchToken);
            }
            ack.U32(chunksHad);
            if (settings.watching) {
                ack.U32(static_cast<uint32_t>(watchUpTo));
            }
            Send(ack.out);
        } else {
            for (const NetAddress &to : candidates) {
                SendTo(to, greeting);
                // (spectating, and no answer yet: from the relay's address too, for a host that hears only its packets)
                if (settings.watching && now - began > kRelayAfter) {
                    socket.SendRelayed(to, greeting.data(), greeting.size());
                }
            }
        }
        sent = now;
    }
    int got;
    while ((got = socket.Receive(packet, sizeof(packet), from)) >= 0) {
        if (TakeStun(packet, got, from) || got < 5 || memcmp(packet, kMagic, 4)) {
            continue;
        }
        if (packet[4] == kPunch) {
            Punched(from);
            continue;
        }
        // (a viewer takes only what comes from the host's addresses: anyone else could send it a game)
        if (settings.watching && std::none_of(candidates.begin(), candidates.end(), [&](const NetAddress &a) { return a == from; })) {
            continue;
        }
        Reader in(packet, static_cast<size_t>(got));
        if (packet[4] == kRefuse) {
            error = in.Text();
            return -1;
        }
        if (packet[4] == kPiece && welcomed && from == peer) {
            lastHeard = now;
            const uint32_t n = in.U32();
            const size_t size = in.U16();
            const size_t at = static_cast<size_t>(n) * kChunk;
            if (n < chunks && in.Has(size) && at + size <= state.size()) {
                memcpy(state.data() + at, in.at, size);
                had[n] = true;
                while (chunksHad < chunks && had[chunksHad]) {
                    chunksHad++;
                }
            }
            if (chunksHad == chunks) {
                // (all here: the host's game, as this side's)
                std::vector<uint8_t> raw(stateSize);
                uLongf size = static_cast<uLongf>(stateSize);
                if (uncompress(raw.data(), &size, state.data(), static_cast<uLong>(state.size())) != Z_OK || size != stateSize) {
                    error = "The host's game did not come whole.";
                    return -1;
                }
                if (!game.PutBackState(raw)) {
                    error = "The host's game could not be taken (another version of the game?).";
                    return -1;
                }
                lastHeard = now;
                BeginSet(game);
                if (settings.watching) {
                    set.Load(watchSaved); // (the host's counts as of the frame this viewer begins at)
                    fprintf(stderr, "online: spectating from confirmed frame %llu\n", static_cast<unsigned long long>(watchStart));
                    SayReached();
                    return 1;
                }
                fprintf(stderr, "online: the match is on: you are player %d (%d frame%s of delay, the other player %d)\n", local + 1, delay,
                        delay == 1 ? "" : "s", theirDelay);
                SayReached();
                return 1;
            }
            continue;
        }
        if (packet[4] != kWelcome || welcomed) {
            continue;
        }
        peer = from;
        lastHeard = now;
        fprintf(stderr, "online: the host's welcome came %s\n", socket.HeardThrough(from) ? "through this side's relay" : "directly");
        if (in.U16() != kProtocol) {
            error = "The two copies of the game are different versions: update both.";
            return -1;
        }
        StartAt(settings.delay, in.U8()); // (this side's own delay, and the host's)
        const int sideFlags = in.U8();
        hostPlayer = sideFlags & 1;
        sidesTied = (sideFlags & 2) != 0;
        local = settings.watching ? hostPlayer : 1 - hostPlayer; // (a viewer runs the host's side's as its own)
        remote = 1 - local;
        std::map<std::string, int> host;
        const std::string features = in.Text();
        for (size_t at = 0; at < features.size();) {
            const size_t comma = std::min(features.find(',', at), features.size());
            const std::string item = features.substr(at, comma - at);
            const size_t eq = item.find('=');
            if (eq != std::string::npos) {
                host[item.substr(0, eq)] = atoi(item.c_str() + eq + 1);
            }
            at = comma + 1;
        }
        Settle(game, false, host);
        stateSize = in.U32();
        state.assign(in.U32(), 0);
        if (!in.ok || stateSize == 0 || state.empty() || state.size() > (64u << 20)) {
            error = "The host's welcome did not make sense.";
            return -1;
        }
        theirName = in.Text();
        const std::string hostOwn = in.Text();
        if (settings.watching) {
            // (a viewer's welcome: where it begins, the second player's name and own features, the set's counts then. The
            // host's own features, its autofire, are the first player's here)
            watchStart = in.U32();
            guestName = in.Text();
            TakeTheirFeatures(in.Text());
            for (uint32_t &value : watchSaved) {
                value = in.U32();
            }
            const std::vector<int> first = OwnValues(hostOwn);
            for (size_t i = 0; i < AllFeatures().size(); i++) {
                if (PlayersOwn(AllFeatures()[i].name)) {
                    game.SetFeatureForNow(i, first[i]);
                }
            }
            current = watchUpTo = watchStart;
        } else {
            TakeTheirFeatures(hostOwn);
        }
        if (!in.ok) {
            error = "The host's welcome did not make sense.";
            return -1;
        }
        chunks = static_cast<uint32_t>((state.size() + kChunk - 1) / kChunk);
        had.assign(chunks, false);
        welcomed = true;
        sent = 0; // (the first ack at once)
    }
    return 0;
}

bool Netplay::PlayersOwn(const std::string &featureName) {
    return featureName.rfind("autofire_", 0) == 0;
}

bool Netplay::OwnFeature(const recomp::FeatureInfo &feature) {
    return Shared(feature) == Share::Own;
}

std::string Netplay::OwnFeaturesText(NetGame &game) const {
    std::string text;
    for (size_t i = 0; i < AllFeatures().size(); i++) {
        if (PlayersOwn(AllFeatures()[i].name) && game.Feature(i)) {
            text += AllFeatures()[i].name + "=" + std::to_string(game.Feature(i)) + ",";
        }
    }
    return text;
}

void Netplay::TakeTheirFeatures(const std::string &text) {
    theirFeatures = OwnValues(text);
}

std::string Netplay::Name(int player) const {
    if (settings.watching) {
        return Printable(player == hostPlayer ? theirName : guestName, kNameMost); // (the host's, and the one who joined it)
    }
    return Printable(player == local ? settings.name : theirName, kNameMost);
}

void Netplay::Say(const std::string &text) {
    const std::string line = Printable(text, kChatMost);
    if (!line.empty()) {
        unheard.push_back({said++, line});
        SendChat(0);
    }
}

std::vector<std::string> Netplay::TakeHeard() {
    std::vector<std::string> taken;
    taken.swap(heard);
    return taken;
}

// The lines the other side hasn't said it has, in order, now and then until it has (a line is a packet: what the
// chat sends is small beside the controls, sent every frame)
void Netplay::SendChat(uint64_t now) {
    if (unheard.empty() || now - saidAt < 250) {
        return;
    }
    for (const auto &[n, text] : unheard) {
        Writer line(kChat);
        line.U32(n);
        line.Text(text);
        Send(line.out);
    }
    saidAt = NowMs();
}

uint64_t Netplay::ResetAt() const {
    if (mineResetAt && theirResetAt) {
        return std::min(mineResetAt, theirResetAt);
    }
    return mineResetAt ? mineResetAt : theirResetAt;
}

bool Netplay::AskReset(int kind) {
    if (settings.watching || !ended.empty() || ResetAt() || (kind != kResetGame && local != hostPlayer)) {
        return false;
    }
    mineResetKind = kind;
    // (far enough on that the other side hasn't run to it: it is ahead of this side's controls by kMostAhead frames at
    // most, and has them up to localUpTo; Ready makes both wait there for the other's)
    mineResetAt = localUpTo + kMostAhead + 2;
    SendInputs();
    return true;
}

int Netplay::Ping() const {
    return std::max(0, static_cast<int>(std::lround(ping - frameSeconds * 1000)));
}

int Netplay::Jitter() const {
    return static_cast<int>(std::lround(jitter));
}

void Netplay::RollbackSecond(uint64_t now) {
    const uint64_t second = now / 1000;
    if (second == rollbackSecond) {
        return;
    }
    // (the second just over is the last whole one; a second or more with none in between: none)
    rollbackLastCount = second == rollbackSecond + 1 ? rollbackCount : 0;
    rollbackLastMost = second == rollbackSecond + 1 ? rollbackMost : 0;
    rollbackSecond = second;
    rollbackCount = rollbackMost = 0;
}

void Netplay::Rollbacks(int &count, int &most) {
    RollbackSecond(NowMs());
    count = rollbackLastCount;
    most = rollbackLastMost;
}

uint64_t Netplay::Silent() const {
    return NowMs() - lastHeard;
}

bool Netplay::Relayed() const {
    return socket.Through(peer) || socket.HeardThrough(peer) || (relayHeard && NowMs() - relayHeard < 5000);
}

void Netplay::SayReached() {
    // (the way this side's packets go, and the way the other side's come)
    uint32_t ip = 0;
    int port = 0;
    const bool four = AsFour(peer, ip, port);
    std::string how;
    if (socket.Through(peer)) {
        how = "through this side's relay";
    } else if (relayHeard && NowMs() - relayHeard < 5000) {
        how = "directly to the other side's relay address (its side found no direct way)";
    } else if (!settings.hosting && joinCode.empty()) {
        how = "directly, at the address typed";
    } else {
        how = std::string("directly, at ") + (four && portmap::Private(ip) ? "a home network's address" : "an internet address") +
              (Among(candidates, peer) ? " the service gave"
               : candidates.empty()    ? ""
                                       : " the service didn't give (its strict router's own port for this side)");
    }
    how += socket.HeardDirectly(peer) ? "; its packets come directly"
           : socket.HeardThrough(peer) ? "; its packets come through this side's relay (no direct way answered)"
                                       : "";
    if (how != reachedSaid) {
        reachedSaid = how;
        fprintf(stderr, "online: the other side is reached %s. This side's ways: internet address %s, router's forward %s, relay %s\n",
                how.c_str(), seenAs.empty() ? "unknown" : "known", forward.ok ? "made" : "none", socket.RelayReady() ? "ready" : "none");
    }
}

// A viewer's hello: the same game and build as the players', and the token the service gave it (the host lets in only
// those the service named)
void Netplay::WatchHello() {
    Writer hello(kWatchHello);
    hello.U16(kProtocol);
    hello.Text(gameId);
    hello.U32(build);
    hello.Text(RECOMP_VERSION);
    hello.Text(settings.name);
    hello.Text(watchToken);
    greeting = hello.out;
}

// Whether a viewer is waiting for the game to begin from
bool Netplay::NeedsSnapshot() const {
    return settings.hosting && settings.spectators && std::any_of(viewers.begin(), viewers.end(), [](const Viewer &v) { return v.welcome.empty(); });
}

// The game kept for the viewers waiting (Frame), made into their welcome once every frame before it is confirmed, so
// that the set's counts before it are known
void Netplay::WatchFinish(NetGame &game) {
    if (!watchRawHeld || confirmed < watchRawAt) {
        return;
    }
    const std::array<uint32_t, FirstTo::kSaved> saved = watchRawAt == confirmed ? set.Saved() : setBefore[watchRawAt % kInputs];
    std::vector<uint8_t> welcome, packed;
    size_t rawSize = 0;
    bool made = false;
    for (Viewer &v : viewers) {
        if (!v.welcome.empty()) {
            continue;
        }
        if (!made) {
            MakeWelcome(game, watchRaw, true, static_cast<uint32_t>(watchRawAt), saved, welcome, packed, rawSize);
            made = true;
            fprintf(stderr, "online: the game for a spectator, from frame %llu: %zu bytes, %zu compressed\n",
                    static_cast<unsigned long long>(watchRawAt), rawSize, packed.size());
        }
        v.welcome = welcome;
        v.state = packed;
        v.start = v.ack = static_cast<uint32_t>(watchRawAt);
        v.pieces = 0;
    }
    watchRaw.clear();
    watchRawHeld = false;
}

// The viewers' packets (hosting, the match on): a hello (one the service named), the acknowledgements, a goodbye
void Netplay::WatchPacket(const uint8_t *data, size_t size, const NetAddress &from) {
    Reader in(data, size);
    auto found = std::find_if(viewers.begin(), viewers.end(), [&](const Viewer &v) { return v.address == from; });
    if (data[4] == kWatchHello) {
        const unsigned protocol = in.U16();
        const std::string game = in.Text();
        const uint32_t theirs = in.U32();
        const std::string version = in.Text();
        const std::string name = Printable(in.Text(), kNameMost);
        const std::string token = in.Text();
        const bool invited = settings.service == "off" || std::any_of(invitedViewers.begin(), invitedViewers.end(),
                                                                        [&](const auto &v) { return v.first == token && v.second == from; });
        if (!in.ok || !invited || token.empty() || token.size() > 64) {
            return;
        }
        if (protocol != kProtocol || game != gameId || theirs != build || version != RECOMP_VERSION) {
            Writer refuse(kRefuse);
            refuse.Text("Watching needs the same game and build as the players.");
            SendTo(from, refuse.out);
            return;
        }
        if (found == viewers.end()) {
            if (viewers.size() >= 8) {
                return;
            }
            Viewer v;
            v.address = from;
            v.token = token;
            v.name = name;
            v.heard = NowMs();
            viewers.push_back(std::move(v));
            fprintf(stderr, "online: spectator connected (%zu)\n", viewers.size());
        } else if (found->token == token) {
            found->heard = NowMs();
        }
        return;
    }
    if (found == viewers.end()) {
        return;
    }
    if (data[4] == kBye) {
        viewers.erase(found);
        fprintf(stderr, "online: a spectator left (%zu)\n", viewers.size());
        return;
    }
    if (data[4] != kWatchAck) {
        return;
    }
    const std::string token = in.Text();
    const uint32_t pieces = in.U32(), ack = in.U32();
    Viewer &v = *found;
    // (what it says it has can't be more than there is, or before where it began)
    if (!in.ok || token != v.token || v.welcome.empty() || pieces > (v.state.size() + kChunk - 1) / kChunk || ack < v.start || ack > confirmed) {
        return;
    }
    v.pieces = std::max(v.pieces, pieces);
    v.ack = std::max(v.ack, ack);
    v.heard = NowMs();
}

// To each viewer, every 40 ms: its game, in pieces, until it has it; then the real controls of the frames it hasn't
// said it has (a packet with none is its keepalive). One that has said nothing for 10 seconds, or fallen further behind
// than the controls kept, is let go
void Netplay::WatchSend() {
    if (!settings.hosting || !settings.spectators) {
        return;
    }
    const uint64_t now = NowMs();
    for (auto it = viewers.begin(); it != viewers.end();) {
        Viewer &v = *it;
        if (now - v.heard > 10000 || (!v.welcome.empty() && confirmed > uint64_t(v.ack) + kWatchFrames - 128)) {
            Writer bye(kRefuse);
            bye.Text("The connection to the match fell behind. Choose Watch to reconnect.");
            SendTo(v.address, bye.out);
            it = viewers.erase(it);
            continue;
        }
        ++it;
        if (v.welcome.empty() || now - v.sent < 40) {
            continue; // (no game for it yet: Frame makes one)
        }
        v.sent = now;
        const uint32_t pieces = static_cast<uint32_t>((v.state.size() + kChunk - 1) / kChunk);
        if (v.pieces < pieces) {
            if (!v.pieces) {
                SendTo(v.address, v.welcome);
            }
            for (uint32_t n = v.pieces; n < pieces && n < v.pieces + 4; n++) {
                Writer piece(kPiece);
                piece.U32(n);
                const size_t at = static_cast<size_t>(n) * kChunk;
                piece.Bytes(v.state.data() + at, std::min(kChunk, v.state.size() - at));
                SendTo(v.address, piece.out);
            }
        } else {
            Writer inputs(kWatchControls);
            inputs.Text(v.token);
            inputs.U32(v.ack);
            const uint32_t count = static_cast<uint32_t>(std::min<uint64_t>(64, confirmed - v.ack));
            inputs.U8(static_cast<uint8_t>(count));
            for (uint32_t n = 0; n < count; n++) {
                const WatchInput &f = watchInputs[(v.ack + n) % kWatchFrames];
                for (const uint16_t value : f.players) {
                    inputs.U16(value);
                }
                inputs.U32(f.hash);
                inputs.U8(f.reset);
            }
            SendTo(v.address, inputs.out);
        }
    }
}

// The service names the viewers who have asked to watch (and where they are), every 2 seconds while the match is on:
// the match is "active" there then, which is what lists it for watching. Each one named is sent a packet, to open the
// host's router to it
void Netplay::WatchService() {
    if (!settings.hosting || !settings.spectators || code.empty() || secret.empty()) {
        return;
    }
    const uint64_t now = NowMs();
    if (watchAsking.valid()) {
        if (watchAsking.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            return;
        }
        const HttpAnswer answer = watchAsking.get();
        if (answer.status == 200) {
            invitedViewers.clear();
            for (const std::string &item : JsonList(answer.body, "watchers")) {
                const size_t split = item.find('@');
                if (split == std::string::npos || split > 64) {
                    continue;
                }
                std::string host, ignored;
                int port = 0;
                NetAddress address;
                UdpSocket::Split(item.substr(split + 1), host, port);
                if (port && UdpSocket::Resolve(host, port, address, ignored)) {
                    invitedViewers.push_back({item.substr(0, split), address});
                    // (its IP let through the relay, as a player's is; and a punch from the relay's address too)
                    socket.Permit(address);
                    Writer punch(kPunch);
                    SendTo(address, punch.out);
                    if (std::none_of(viewers.begin(), viewers.end(), [&](const Viewer &v) { return v.address == address; })) {
                        socket.SendRelayed(address, punch.out.data(), punch.out.size());
                    }
                }
            }
        }
    }
    if (now - watchAsked < 2000) {
        return;
    }
    watchAsked = now;
    watchAsking = std::async(std::launch::async, [url = settings.service + "/v1/host/" + code.substr(0, 3) + code.substr(4) + "?secret=" + secret + "&active=1"] {
        const auto [status, body] = Http("GET", url, "");
        return HttpAnswer{status, body};
    });
}

// The viewers are told the match is over (once)
void Netplay::ByeViewers() {
    if (byeSaid || viewers.empty()) {
        return;
    }
    byeSaid = true;
    Writer bye(kBye);
    for (const Viewer &v : viewers) {
        for (int n = 0; n < 2; n++) {
            socket.Send(v.address, bye.out.data(), bye.out.size());
        }
    }
}

// A viewer's frame: the players' real controls for it, run as the game ran with them; the set counted as the players
// count it, and the game's hash compared where the host sent one
void Netplay::FrameWatching(NetGame &game) {
    const uint64_t at = current;
    const WatchInput f = watchInputs[at % kWatchFrames];
    if (f.reset) {
        resetKind = std::clamp(f.reset - 1, 0, kResetVersus);
        game.Reset(resetKind); // (Reset game was done before this frame, as the host did it)
        epoch++;
        resetBy = hostPlayer;
    }
    game.Step(f.players.data(), true);
    frames++;
    if (countsSets) {
        CountSet(at, Training() ? FirstTo::Frame{} : game.SetFrame(), f.players[0], f.players[1]);
    }
    if (f.hash || controlsLog || (hashFile && (at + 1) % kHashEvery == 0)) {
        const uint32_t hash = game.StateHash();
        if (controlsLog) {
            fprintf(controlsLog, "%llu %04x %04x %08x\n", static_cast<unsigned long long>(at), f.players[0], f.players[1], hash);
        }
        if (hashFile && (at + 1) % kHashEvery == 0) {
            fprintf(hashFile, "%llu %08x\n", static_cast<unsigned long long>(at + 1), hash);
        }
        if (f.hash && hash != f.hash && ended.empty()) {
            ended = "The game here came apart from the match (a desync at frame " + std::to_string(at + 1) + "): watching is stopped.";
            failed = true;
        }
    }
    current = at + 1;
    Report();
}

// (what tests hold back goes before the match does; the router's forward taken away: the match is over. One still
// being made is waited for, to be taken away too)
Netplay::~Netplay() {
    while (!late.empty()) {
        socket.Send(late.front().to, late.front().data.data(), late.front().data.size());
        late.pop_front();
    }
    ByeViewers();
    if (forwardLookup.valid()) {
        forward = forwardLookup.get();
    }
    portmap::Close(forward);
}

bool Netplay::Connect(NetGame &game, std::string &error) {
    if (!Begin(game, error)) {
        return false;
    }
    int state;
    while ((state = Waiting(game, error)) == 0) {
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return state > 0;
}

void Netplay::SendInputs() {
    Writer out(kControls);
    out.U32(static_cast<uint32_t>(current));
    out.U32(static_cast<uint32_t>(remoteUpTo));
    const uint64_t first = std::max<uint64_t>(remoteAck, localUpTo > 64 ? localUpTo - 64 : 0);
    out.U32(static_cast<uint32_t>(first));
    out.U8(static_cast<uint8_t>(localUpTo - first));
    for (uint64_t at = first; at < localUpTo; at++) {
        out.U16(localInput[at % kInputs]);
    }
    out.U16(static_cast<uint16_t>(static_cast<int16_t>(std::lround(std::clamp(ahead, -100.0, 100.0) * 100))));
    out.U32(static_cast<uint32_t>(lastHashFrame));
    out.U32(lastHash);
    const uint64_t now = NowMs();
    out.U32(static_cast<uint32_t>(now));
    out.U32(echo);
    out.U32(static_cast<uint32_t>(echoAt ? now - echoAt : 0));
    out.U8(static_cast<uint8_t>(epoch));
    out.U32(static_cast<uint32_t>(mineResetAt));
    out.U8(static_cast<uint8_t>(mineResetKind));
    // (this side's events of the frames whose controls are in the packet: they come with them)
    const auto from = events[local].lower_bound(first), to = events[local].lower_bound(localUpTo);
    out.U8(static_cast<uint8_t>(std::min<size_t>(std::distance(from, to), 255)));
    size_t n = 0;
    for (auto it = from; it != to && n < 255; ++it, ++n) {
        out.U32(static_cast<uint32_t>(it->first));
        out.Text(it->second);
    }
    out.U8(static_cast<uint8_t>(std::min<size_t>(settings.hosting ? viewers.size() : 0, 255))); // (hosting: the spectators)
    Send(out.out);
}

void Netplay::Take(const uint8_t *data, size_t size) {
    Reader in(data, size);
    if (settings.watching && data[4] == kWatchControls) {
        // (the real controls of the frames from `first`, those before watchUpTo that this viewer has already ignored)
        const std::string token = in.Text();
        const uint64_t first = in.U32();
        const unsigned count = in.U8();
        std::vector<WatchInput> frames(count);
        for (WatchInput &f : frames) {
            for (uint16_t &value : f.players) {
                value = in.U16();
            }
            f.hash = in.U32();
            f.reset = in.U8();
        }
        if (!in.ok || token != watchToken || first > watchUpTo || first + count > current + kWatchFrames) {
            return;
        }
        for (uint64_t at = watchUpTo; at < first + count; at++) {
            watchInputs[at % kWatchFrames] = frames[at - first];
        }
        watchUpTo = std::max(watchUpTo, first + count);
        lastHeard = NowMs();
        return;
    }
    if (settings.watching && data[4] != kBye && data[4] != kRefuse) {
        return; // (a viewer takes nothing else: no chat, no controls of players)
    }
    if (data[4] == kBye || data[4] == kRefuse) {
        if (ended.empty()) { // (the first reason is the one: a desync is followed by a goodbye)
            ended = data[4] == kBye ? (settings.watching ? "The match ended." : "The other player left.") : in.Text();
            failed = data[4] == kRefuse;
            left = data[4] == kBye;
        }
        return;
    }
    if (data[4] == kChat) {
        // (the next line, or one again that is already here: either way, how many have come is said back)
        const uint32_t n = in.U32();
        const std::string text = Printable(in.Text(), kChatMost);
        if (in.ok && n == heardUpTo) {
            heardUpTo++;
            if (!text.empty()) {
                heard.push_back(text);
            }
        }
        Writer ack(kChatAck);
        ack.U32(heardUpTo);
        Send(ack.out);
        return;
    }
    if (data[4] == kRelay) {
        const bool first = !relayHeard;
        relayHeard = NowMs(); // (the other side reaches this one through its relay)
        if (first) {
            SayReached();
        }
        return;
    }
    if (data[4] == kChatAck) {
        const uint32_t upTo = in.U32();
        while (in.ok && !unheard.empty() && unheard.front().first < upTo) {
            unheard.pop_front();
        }
        return;
    }
    if (data[4] != kControls) {
        return;
    }
    const uint64_t frame = in.U32(), ack = in.U32(), first = in.U32();
    const unsigned count = in.U8();
    uint16_t inputs[256];
    for (unsigned n = 0; n < count; n++) {
        inputs[n] = in.U16();
    }
    const double theirs = static_cast<int16_t>(in.U16()) / 100.0;
    const uint64_t hashFrame = in.U32();
    const uint32_t hash = in.U32();
    const uint32_t sentAt = in.U32(), echoed = in.U32(), held = in.U32();
    const uint8_t theirEpoch = in.U8();
    const uint32_t resetAt = in.U32();
    const int resetAsked = in.U8();
    std::vector<std::pair<uint64_t, std::string>> said(in.U8());
    for (auto &[at, text] : said) {
        at = in.U32();
        text = in.Text();
    }
    const int spectators = in.U8();
    if (!in.ok) {
        return;
    }
    if (!settings.hosting) {
        spectatorsSaid = spectators;
    }
    // (a Reset game asked for in the epoch this side is in; one of another is stale, or the other side's is ahead and
    // comes again when this side has done the one before it; it stays once it has come, until the reset is done)
    // (a training session's start or end is the host's only)
    if (resetAt && theirEpoch == static_cast<uint8_t>(epoch)) {
        theirResetAt = resetAt;
        theirResetKind = remote == hostPlayer && resetAsked <= kResetVersus ? resetAsked : kResetGame;
    }
    lastHeard = NowMs();
    remoteFrame = std::max(remoteFrame, frame);
    remoteAck = std::max(remoteAck, ack);
    theirAhead = theirs;
    for (uint64_t at = remoteUpTo; at < first + count; at++) {
        if (at >= first && at < anchor + kInputs) {
            remoteInput[at % kInputs] = inputs[at - first];
            remoteUpTo = at + 1;
        }
    }
    // (the other side's events of the frames now come: those run on a guess are run again from the first, Frame)
    for (const auto &[at, text] : said) {
        if (at < remoteUpTo && at >= confirmed && events[remote].emplace(at, text).second) {
            eventFrom = std::min(eventFrom, at);
        }
    }
    if (hashFrame) {
        theirHashes[hashFrame] = hash;
    }
    echo = sentAt;
    echoAt = NowMs();
    if (echoed) {
        const double rtt = static_cast<double>(static_cast<uint32_t>(static_cast<uint32_t>(NowMs()) - echoed - held));
        if (rtt < 10000) {
            if (ping) {
                jitter = jitter * 0.9 + std::abs(rtt - ping) * 0.1; // (how far the times differ from the ping, on average)
            }
            ping = ping ? ping * 0.9 + rtt * 0.1 : rtt;
        }
    }
}

void Netplay::Pump() {
    const uint64_t now = NowMs();
    while (!late.empty() && late.front().due <= now) {
        socket.Send(late.front().to, late.front().data.data(), late.front().data.size());
        late.pop_front();
    }
}

void Netplay::KeepAlive() {
    Pump();
    if (settings.watching) {
        // (a viewer's game made anew as the host's was: the host is told this one is still here)
        Writer ack(kWatchAck);
        ack.Text(watchToken);
        ack.U32(chunks);
        ack.U32(static_cast<uint32_t>(watchUpTo));
        Send(ack.out);
    } else {
        SendInputs();
        WatchSend(); // (the viewers kept too, through a long reset: a training session's run takes seconds)
    }
    uint8_t packet[2048];
    NetAddress from;
    int got;
    while ((got = socket.Receive(packet, sizeof(packet), from)) >= 0) {
        if (got >= 5 && !memcmp(packet, kMagic, 4) && from == peer && !(packet[4] == kWelcome && !settings.hosting && !settings.watching)) {
            Take(packet, static_cast<size_t>(got));
        } else if (got >= 5 && !memcmp(packet, kMagic, 4) && settings.hosting && settings.spectators &&
                   (packet[4] == kWatchHello || packet[4] == kWatchAck || packet[4] == kBye)) {
            WatchPacket(packet, static_cast<size_t>(got), from);
        }
    }
}

bool Netplay::Ready() {
    const uint64_t frame = current;
    Pump();
    WatchService();
    uint8_t packet[2048];
    NetAddress from;
    int got;
    while ((got = socket.Receive(packet, sizeof(packet), from)) >= 0) {
        if (got >= 5 && !memcmp(packet, kMagic, 4) && from == peer) {
            if (packet[4] == kWelcome && !settings.hosting && !settings.watching) {
                continue; // (the host had not heard yet: our controls tell it)
            }
            Take(packet, static_cast<size_t>(got));
        } else if (got >= 5 && !memcmp(packet, kMagic, 4) && settings.hosting && settings.spectators &&
                   (packet[4] == kWatchHello || packet[4] == kWatchAck || packet[4] == kBye)) {
            WatchPacket(packet, static_cast<size_t>(got), from);
        }
    }
    if (settings.watching) {
        // A viewer: the host is told how far it has the controls (so they are sent on, and not again), and it runs a
        // frame while it has that frame's. Nothing is waited for in time, and nothing guessed
        const uint64_t now = NowMs();
        if (ended.empty() && now - lastHeard > 5000) {
            ended = "Lost the connection to the host.";
            failed = lost = true;
        }
        if (!ended.empty()) {
            return false;
        }
        if (now - watchSent >= 30) {
            Writer ack(kWatchAck);
            ack.Text(watchToken);
            ack.U32(chunks);
            ack.U32(static_cast<uint32_t>(watchUpTo));
            Send(ack.out);
            watchSent = now;
        }
        return frame < watchUpTo;
    }
    WatchSend();
    Compare();
    SendChat(NowMs());
    // (the other side reached through this side's relay: told so every 2 seconds, so its RELAY tag shows too)
    if (socket.Through(peer) || socket.HeardThrough(peer)) {
        if (NowMs() - relayNoted >= 2000) {
            Send(Writer(kRelay).out);
            relayNoted = NowMs();
        }
    }
    if (!relaySaid && Relayed()) {
        relaySaid = true;
        fprintf(stderr, "online: the match goes through a relay\n");
        SayReached();
    }
    if (ended.empty() && NowMs() - lastHeard > 5000) {
        ended = "Lost the connection to the other player.";
        failed = lost = true;
    }
    if (!ended.empty()) {
        return false;
    }
    SendHeld(); // (any early frame not yet settled: flush before waiting or advancing)
    // Too far ahead of the other side's controls: wait for them
    if (frame >= remoteUpTo + mostAhead) {
        waits++;
        SendInputs();
        return false;
    }
    // At the frame a Reset game is asked for: the other side's controls for every frame before it, as the reset is
    // done with all of them real (it is never undone by a rollback)
    if (ResetAt() && frame >= ResetAt() && remoteUpTo < ResetAt()) {
        waits++;
        SendInputs();
        return false;
    }
    // Ahead of the other side in time (each side's own idea of how far ahead it is, compared): a tick waited now
    // and then, until even
    if (frame % 60 == 0 && frame != waitedAt && waitTicks == 0) {
        const double by = (ahead - theirAhead) / 2;
        waitTicks = by >= 1 ? std::min(static_cast<int>(by), 8) : 0;
    }
    if (waitTicks > 0 && frame != waitedAt) {
        waitedAt = frame;
        waitTicks--;
        waits++;
        SendInputs();
        return false;
    }
    return true;
}

void Netplay::Run(NetGame &game, uint64_t at, bool shown) {
    // (the events' changes as they were before this frame, then this frame's events: the host's first)
    game.EventsBefore(at);
    for (const int player : {0, 1}) {
        if (const auto it = events[player].find(at); it != events[player].end()) {
            game.Event(player, it->second, at);
        }
    }
    uint16_t players[2] = {};
    players[local] = localInput[at % kInputs];
    // (the other side's, or guessed as the last that came)
    used[at % kInputs] = at < remoteUpTo ? remoteInput[at % kInputs] : remoteUpTo ? remoteInput[(remoteUpTo - 1) % kInputs] : 0;
    players[remote] = used[at % kInputs];
    game.Step(players, shown);
    if (shown) {
        shownWith = {players[0], players[1]};
        shownRan = true;
    }
    if (countsSets) {
        // (the game's result after it: counted once the frame is confirmed; none in a training session)
        results[at % kInputs] = Training() ? FirstTo::Frame{} : game.SetFrame();
    }
    frames++;
    if ((at + 1) % kHashEvery == 0 || controlsLog) {
        hashes[at % kInputs] = game.StateHash();
    }
}

bool Netplay::ShownFrame(uint16_t players[2]) const {
    if (settings.watching || !shownRan) {
        return false;
    }
    players[0] = shownWith[0];
    players[1] = shownWith[1];
    return true;
}

bool Netplay::Amend(NetGame &game, uint16_t controls) {
    if (!holding || current == 0) {
        return false;
    }
    const uint64_t f = current - 1;
    localInput[(f + delay) % kInputs] = controls;
    if (delay == 0) {
        game.BackEarly();
        Run(game, f, true);
    }
    return true;
}

void Netplay::SendHeld() {
    if (holding) {
        holding = false;
        localUpTo = current + delay;
        SendInputs();
    }
}

void Netplay::Frame(NetGame &game, uint16_t controls, bool hold) {
    if (settings.watching) {
        FrameWatching(game);
        return;
    }
    SendHeld();
    const auto began = std::chrono::steady_clock::now();
    const uint64_t frame = current;
    localInput[(frame + delay) % kInputs] = controls;
    if (!commanded.empty()) {
        // (this side's events, run before the frame its controls are for, here and on the other side alike)
        std::string &line = events[local][frame + delay];
        for (const std::string &text : commanded) {
            line += (line.empty() ? "" : ",") + text;
        }
        commanded.clear();
    }
    // How far ahead of the other side this side is: the frame it is on, over what the other side said last
    ahead = ahead * 0.95 + (static_cast<double>(frame) - static_cast<double>(remoteFrame)) * 0.05;
    if (hold) {
        holding = true;
    } else {
        localUpTo = frame + delay + 1;
        SendInputs();
    }
    if (!anchored) {
        game.Keep(anchorAt); // (the match's first frame: the game as both sides begin it)
        anchor = frame;
        anchored = true;
        game.RecordBegin(frame);
    }
    const uint64_t upTo = std::min(remoteUpTo, frame);
    uint64_t wrong = upTo;
    for (uint64_t at = confirmed; at < upTo; at++) {
        if (used[at % kInputs] != remoteInput[at % kInputs]) {
            wrong = at;
            break;
        }
    }
    if (eventFrom < wrong) {
        wrong = eventFrom; // (an event of the other side's for a frame run without it)
    }
    eventFrom = UINT64_MAX;
    // The next anchor: let go if a guess before it was wrong; the anchor once every frame before it is confirmed
    if (nextOn && wrong < upTo && wrong < next) {
        game.Drop(1 - anchorAt);
        nextOn = false;
    } else if (nextOn && upTo >= next) {
        game.Drop(anchorAt);
        anchorAt = 1 - anchorAt;
        anchor = next;
        nextOn = false;
        anchors++;
    }
    // A wrong guess since the last frame that had the real controls, or the anchor left too far behind: back to the
    // anchor, and on to here again, unseen and unheard (the sound of those frames has been heard), the anchor moved
    // on to the newest frame that has the real controls on the way
    const bool stale = upTo > anchor && frame - anchor >= static_cast<uint64_t>(kAnchorMost);
    // (a viewer waiting for the game: it is taken as the anchor has it, by going back to it, as a rollback does, so
    // what is sent is a game every frame before which has both players' real controls)
    const bool snapshot = NeedsSnapshot() && !watchRawHeld;
    if (wrong < upTo || stale || snapshot) {
        const auto rerunBegan = std::chrono::steady_clock::now();
        if (nextOn) {
            game.Drop(1 - anchorAt);
            nextOn = false;
        }
        const uint64_t from = anchor;
        game.BackTo(anchorAt);
        if (snapshot) {
            game.KeepState(watchRaw);
            watchRawAt = from;
            watchRawHeld = true;
        }
        for (uint64_t at = from; at < frame; at++) {
            if (at == upTo && at != anchor) {
                game.Keep(anchorAt);
                anchor = at;
                anchors++;
            }
            Run(game, at, false);
        }
        rollbacks += wrong < upTo;
        if (wrong < upTo) {
            // (the Network stats readout's: this second's rollbacks, and the most frames one went back)
            RollbackSecond(NowMs());
            rollbackCount++;
            rollbackMost = std::max(rollbackMost, static_cast<int>(frame - wrong));
        }
        rerun += frame - from;
        rerunSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - rerunBegan).count();
        mostRerun = std::max(mostRerun, static_cast<int>(frame - from));
    }
    // The frames that now have the real controls: their hashes, to compare (and to the hash log)
    for (uint64_t at = confirmed; at < upTo; at++) {
        if (settings.spectators) {
            // (what a viewer is sent for this frame, and the set's counts before it, for one who begins here)
            WatchInput &watch = watchInputs[at % kWatchFrames];
            // (each player's, in the game's order: the host is player 1 unless Preferred side gave it player 2)
            watch.players = {hostPlayer == 0 ? localInput[at % kInputs] : remoteInput[at % kInputs],
                             hostPlayer == 0 ? remoteInput[at % kInputs] : localInput[at % kInputs]};
            watch.hash = (at + 1) % kHashEvery == 0 ? hashes[at % kInputs] : 0;
            const auto kept = watchResets.find(at);
            watch.reset = kept == watchResets.end() ? 0 : kept->second;
            if (kept != watchResets.end()) {
                watchResets.erase(kept);
            }
            setBefore[at % kInputs] = set.Saved();
        }
        if (countsSets) {
            // (the set: a game won, from both sides' real controls; or, the set won, both players' rematch asked in this
            // frame: the set from 0-0 again here, on both sides alike)
            CountSet(at, results[at % kInputs], localInput[at % kInputs], remoteInput[at % kInputs]);
        }
        {
            // (match replays: what each player held in the frame, for the frames that have the real controls)
            const uint16_t pads[2] = {local ? remoteInput[at % kInputs] : localInput[at % kInputs],
                                      local ? localInput[at % kInputs] : remoteInput[at % kInputs]};
            game.RecordFrame(at, pads, (at + 1) % kHashEvery == 0 ? hashes[at % kInputs] : 0);
        }
        if (controlsLog) {
            // (--net-log: each confirmed frame's controls, both players', and the game after it)
            fprintf(controlsLog, "%llu %04x %04x %08x\n", static_cast<unsigned long long>(at), local ? remoteInput[at % kInputs] : localInput[at % kInputs],
                    local ? localInput[at % kInputs] : remoteInput[at % kInputs], hashes[at % kInputs]);
        }
        if ((at + 1) % kHashEvery == 0) {
            const uint32_t hash = hashes[at % kInputs];
            ourHashes[at + 1] = hash;
            lastHashFrame = at + 1;
            lastHash = hash;
            if (hashFile) {
                fprintf(hashFile, "%llu %08x\n", static_cast<unsigned long long>(at + 1), hash);
            }
        }
    }
    confirmed = upTo;
    // (the events no frame will be run with again, nor sent again: before the anchor and what the other side has)
    for (auto &stream : events) {
        stream.erase(stream.begin(), stream.lower_bound(std::min(anchor, remoteAck)));
    }
    WatchFinish(game);
    Compare();
    // Reset game: every frame before this has both sides' real controls (Ready waited for them), so nothing is gone back
    // to from here; the moments kept are let go, the board made anew, and kept again as the match's first was
    if (ResetAt() && frame >= ResetAt()) {
        resetBy = mineResetAt && (!theirResetAt || mineResetAt < theirResetAt || (mineResetAt == theirResetAt && local == hostPlayer)) ? local : remote;
        resetKind = resetBy == local ? mineResetKind : theirResetKind;
        if (nextOn) {
            game.Drop(1 - anchorAt);
            nextOn = false;
        }
        game.Drop(anchorAt);
        if (settings.spectators) {
            watchResets[frame] = static_cast<uint8_t>(resetKind + 1); // (a viewer does it before this frame too)
        }
        mineResetAt = theirResetAt = 0;
        mineResetKind = theirResetKind = kResetGame;
        epoch++;
        game.Reset(resetKind);
        anchorAt = 0;
        game.Keep(anchorAt);
        anchor = frame;
        game.RecordBegin(frame);
        // (the hashes before the reset are compared already; the game's own state, and so its hashes after it, begin again)
    }
    // Before the frame itself: with every frame before it confirmed, the anchor moved on to it now and then (keeping
    // the game takes a moment); otherwise the game kept here as the next anchor, if there is none yet
    if (frame > anchor && !nextOn) {
        const auto keepBegan = std::chrono::steady_clock::now();
        if (upTo == frame) {
            if (frame - anchor >= static_cast<uint64_t>(kAnchorEvery)) {
                game.Keep(anchorAt);
                anchor = frame;
                anchors++;
                frontAnchors++;
            }
        } else {
            game.Keep(1 - anchorAt);
            next = frame;
            nextOn = true;
            frontAnchors++;
        }
        anchorSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - keepBegan).count();
    }
    const auto shownBegan = std::chrono::steady_clock::now();
    if (hold && delay == 0) {
        game.KeepEarly();
    }
    Run(game, frame, true);
    shownSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - shownBegan).count();
    current = frame + 1;
    const double took = std::chrono::duration<double>(std::chrono::steady_clock::now() - began).count();
    worst = std::max(worst, took);
    over += took > frameSeconds;
    Report();
}

// The set's count for a frame that has both players' real controls (the frame's result, as the board gave it): a game
// won, or, the set won, both players' rematch asked in this frame: the set from 0-0 again, on every machine alike
void Netplay::CountSet(uint64_t at, const FirstTo::Frame &result, uint16_t first, uint16_t second) {
    const int won = set.Confirm(at, result);
    if (won >= 0) {
        streak[won]++;
        streak[1 - won] = 0;
        fprintf(stderr, "online: player %d won a game (%d in a row); set %s %d-%d%s\n", won + 1, streak[won], set.Format().c_str(),
                set.Score(0), set.Score(1), set.Winner() >= 0 ? ", the set won" : "");
    } else if (set.Winner() >= 0 && (first & kRematchBit) && (second & kRematchBit)) {
        set.Restart();
        rematches++;
        fprintf(stderr, "online: rematch: the %s set from 0-0 again (frame %llu)\n", set.Format().c_str(), static_cast<unsigned long long>(at + 1));
    }
}

void Netplay::BeginSet(NetGame &game) {
    // (both sides have the host's online_first_to now: the joining side took it with the welcome)
    const size_t index = FeatureIndex("online_first_to");
    set.Begin(countsSets && index < AllFeatures().size() ? game.Feature(index) : 0, countsSets);
    results.fill({});
    if (countsSets) {
        fprintf(stderr, "online: set format %s\n", set.Format().c_str());
    }
}

void Netplay::Compare() {
    for (auto it = ourHashes.begin(); it != ourHashes.end();) {
        const auto theirs = theirHashes.find(it->first);
        if (theirs != theirHashes.end()) {
            if (theirs->second != it->second && ended.empty()) {
                ended = "The two games came apart (a desync at frame " + std::to_string(it->first) + "): the match is stopped.";
                failed = true;
                Writer refuse(kRefuse);
                refuse.Text(ended);
                Send(refuse.out);
                Pump();
            }
            it = ourHashes.erase(it);
        } else if (it->first + kHashEvery * 20 < confirmed) {
            it = ourHashes.erase(it); // (theirs never came: lost)
        } else {
            ++it;
        }
    }
    while (!theirHashes.empty() && theirHashes.begin()->first + kHashEvery * 20 < confirmed) {
        theirHashes.erase(theirHashes.begin());
    }
}

void Netplay::Leave() {
    ByeViewers();
    Writer bye(kBye);
    for (int n = 0; n < 3; n++) {
        socket.Send(peer, bye.out.data(), bye.out.size());
    }
}

void Netplay::Report(bool last) {
    const uint64_t now = NowMs();
    if (!last && now - lastReport < 10000) {
        return;
    }
    if (!lastReport && !last) {
        lastReport = now;
        return;
    }
    lastReport = now;
    // (made here, written by the log's thread: the frame does not wait on game.log, port/log_later.h)
    char line[1024];
    snprintf(line, sizeof line, "online: frame %llu, ping %.0f ms, %llu rollbacks (%llu since the last report), %llu frames run again, at most %d at once; "
                                "%llu anchors; %llu ticks waited; a frame at most %.1f ms, %llu over a frame's time; on average a shown frame %.2f ms, "
                                "a frame run again %.2f ms (with the going back), the game kept %.2f ms\n",
             static_cast<unsigned long long>(current), ping, static_cast<unsigned long long>(rollbacks),
             static_cast<unsigned long long>(rollbacks - reportedRollbacks), static_cast<unsigned long long>(rerun), mostRerun,
             static_cast<unsigned long long>(anchors), static_cast<unsigned long long>(waits), worst * 1000, static_cast<unsigned long long>(over),
             current ? shownSeconds * 1000 / current : 0.0, rerun ? rerunSeconds * 1000 / rerun : 0.0,
             frontAnchors ? anchorSeconds * 1000 / frontAnchors : 0.0);
    LogLater(stderr, line);
    if (last) {
        LogFlush();
    }
    reportedRollbacks = rollbacks;
}

} // namespace port
