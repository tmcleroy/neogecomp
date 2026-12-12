// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Tommy McLeroy. Part of neogecomp; from cps2recomp (and the author's CPS-3 toolkit, not yet public).
//
// Online play (docs/ONLINE.md): two copies of the game, one on each player's machine, each running the whole game
// with both players' controls, the game's own two-player mode. Each side sends the other its own player's controls,
// frame by frame, over UDP. A frame does not wait for the other side's: until they come they are guessed (as they
// last were), and when they come and a guess was wrong, the game is put back and run on again with the real ones,
// unseen and unheard (rollback). Neither side is ahead of the other's controls by more than kMostAhead frames: past
// that, it waits.
//
// The rollback here is run-ahead's way of keeping the game (port/hw_neogeo.h: the whole board kept), made exact: the
// sound chips run on in the frames run again, so a game that reads them sees what the other side's saw. One moment is kept, the anchor: the game before
// the first frame whose other player's controls are only guessed. A wrong guess puts the game back to the anchor and
// runs the frames since again; the anchor moves on to the newest frame that has both players' real controls.
//
// --host [PORT] waits for the other player; --join ADDRESS[:PORT] or --join CODE goes to them. The host is player 1.
// Before the first frame the two make sure they are the same game and build, and the joining side takes the host's
// game as it is at the board's reset (with the host's EEPROM: the board settings, difficulty and the like) and the
// features that change play (the Game page's: free play, the slowdown) and the host's Training mode page; the dummy's
// tools and cheats stay off.
// Every second each sends the other a hash of the game as it was at a frame both have the real controls for; if the
// two differ, the games have come apart (a desync), and the match stops, saying so.
//
// Connecting, as cps2recomp's: each side asks two STUN servers where the internet sees its socket (and says when the
// two saw different ports: a strict router), asks the home router to forward a port to it (UPnP or NAT-PMP,
// portmap.h), and asks the service for a relay (a TURN server's address of its own, turn.h); all of these and its
// home network's addresses are told to the other side, which sends to every one. Whatever answers first is used:
// directly (the internet's address, the router's forward, the home network's) wherever that works, and the relay only
// for a side that is heard through nothing else (RELAY by the ping then). The log says which way each side was reached.
//
// Sets, as cps2recomp's (first_to.h): the host's online_first_to is the match's (Casual, or first to 3, 5 or 10
// games). A game is won when one player's side of the board leaves play while the other's plays on (the Neo Geo BIOS's
// player modes: NetGame::SetFrame), from versus play only. Each frame's result is kept with the frame, run again in a
// rollback, and counted only once both sides have its real controls; so the score, each player's win streak (games
// won in a row) and the set's end are the same on both sides without a word between them. Once the set is won its
// winner is shown, and either player can leave or ask for a rematch: when both have (kRematchBit, in the controls of
// the frames both have), the set starts again from 0-0 on the same frame on both sides.
#pragma once

#include "first_to.h"
#include "portmap.h"
#include "turn.h"

#include <array>
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <deque>
#include <future>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace recomp {
struct FeatureInfo;
}

namespace port {

// What online play asks of the game (port/main.cpp)
struct NetGame {
    virtual ~NetGame() = default;
    virtual std::string GameId() const = 0; // (game.cfg's id)
    virtual std::string Title() const = 0;
    virtual uint32_t Build() const = 0; // what both sides must have the same of (the set's program and the translations)
    // The game as it is, whole (the board's own save state), and such a state taken as this side's
    virtual void KeepState(std::vector<uint8_t> &out) = 0;
    virtual bool PutBackState(const std::vector<uint8_t> &in) = 0;
    // (hosting from the game's own play) the match begins from the board's reset: the board made anew
    virtual void MatchComing() = 0;
    // Reset game (Netplay::AskReset): the board made anew and run to the title as the match begins, on both sides at the
    // same frame, with no moment kept (the rollback's keeps are of the old board). `kind`: Netplay::kResetGame, or
    // kResetTraining (the host's: a training session for both, the board run on unseen to the first choice of the match,
    // as the Training mode page's Start training does) or kResetVersus (the host's: the session ended, a Reset game)
    virtual void Reset(int kind) = 0;
    // The features (runtime/game.h's AllFeatures, by index): as they are now, and set for the match only
    virtual int Feature(size_t index) const = 0;
    virtual void SetFeatureForNow(size_t index, int value) = 0;
    // Rollback: the game kept exactly as it is now, in one of two places (`which`: 0 or 1; the anchor and the next
    // one), put back to one (which stays kept), or one let go; and a frame run with both players' controls (`shown`:
    // the newest frame, seen and heard; otherwise unseen and unheard)
    virtual void Keep(int which) = 0;
    virtual void BackTo(int which) = 0;
    virtual void Drop(int which) = 0;
    virtual void KeepEarly() {}
    virtual void BackEarly() {}
    virtual void Step(const uint16_t players[2], bool shown) = 0;
    virtual uint32_t StateHash() = 0;
    virtual double FrameSeconds() const = 0; // (the board's frame)
    // The most frames run on guessed controls before waiting (at most kMostAhead): fewer where a frame run again costs
    // more (Hw::kNetMostAhead: 8 on the Neo Geo)
    virtual int MostAhead() const = 0;
    // Online sets (first_to.h): whether the game says who won a game (a fighting game's), and its result after the frame
    // just run (FirstTo::Frame: -1 outside versus play, 0 while both play, 1 or 2 the player who won)
    virtual bool CountsSets() const {
        return false;
    }
    virtual FirstTo::Frame SetFrame() {
        return {};
    }
    // Match replays (port/match_replay.h): the game as it is now is where a match is kept from (the anchor the match
    // begins with, and again after a Reset game), `at` the frame it is the state before; and then each frame that has both
    // players' real controls, in order, with the game's hash after it where one was made (0: none)
    virtual void RecordBegin(uint64_t /*at*/) {
    }
    virtual void RecordFrame(uint64_t /*at*/, const uint16_t /*players*/[2], uint32_t /*hash*/) {
    }
    // Events (Netplay::Command, cps2recomp's): `player`'s line (0 the host), run before frame `at` on both sides, and again
    // as a rollback runs the frame again. Before each frame is run, EventsBefore(at): what the events changed (the host's
    // training options) put back as they were before that frame, so a frame run again has what it had
    virtual void Event(int /*player*/, const std::string & /*text*/, uint64_t /*at*/) {
    }
    virtual void EventsBefore(uint64_t /*at*/) {
    }
};

// A UDP socket, IPv6 and IPv4 both; the other side's address
struct NetAddress {
    std::array<uint8_t, 128> storage{}; // (a sockaddr_storage)
    int length = 0;
    // (an IPv4 address: as IPv4 too, for a socket that has no IPv6)
    std::array<uint8_t, 16> four{};
    bool hasFour = false;
    bool operator==(const NetAddress &other) const {
        return length == other.length && storage == other.storage;
    }
};
class UdpSocket {
public:
    ~UdpSocket();
    bool Open(int port, std::string &error); // (0: any port)
    int LocalPort() const; // (the port it was given)
    static bool Resolve(const std::string &host, int port, NetAddress &address, std::string &error, bool fourOnly = false);
    // "ADDRESS", "ADDRESS:PORT", an IPv6 address, or "[IPv6]:PORT": the address and the port (`port` unless said)
    static void Split(const std::string &text, std::string &host, int &port);
    void Send(const NetAddress &to, const uint8_t *data, size_t size);
    // A packet that has come (its size), or -1 for none yet
    int Receive(uint8_t *data, size_t size, NetAddress &from);
    bool Six() const {
        return six;
    }
    // (a name for the log: the first send the system refused is said, with why)
    const char *name = "the game's";

private:
    intptr_t handle = -1;
    bool six = false; // (IPv6, and IPv4 through it)
    bool sendRefusedSaid = false;
};

// The match's socket: a UdpSocket, and the relay when there is one (turn.h). Packets to the other side go to it
// directly, unless it was only ever heard through the relay (its packets came to the relayed address), or `only`
// (--net-relay only): then they go wrapped to the relay server. The server's own answers are kept here; a packet of the
// other side's that came through it is given out as from that side.
class RelaySocket {
public:
    bool Open(int port, std::string &error) {
        return raw.Open(port, error);
    }
    int LocalPort() const {
        return raw.LocalPort();
    }
    bool Six() const {
        return raw.Six();
    }
    void Send(const NetAddress &to, const uint8_t *data, size_t size);
    // ... through the relay, though the other side was not heard through it (nothing, when it can't be reached that way)
    void SendRelayed(const NetAddress &to, const uint8_t *data, size_t size);
    int Receive(uint8_t *data, size_t size, NetAddress &from);
    // (the servers, as UdpSocket::Resolve gave them: the next tried when one says nothing for a moment (its port
    // blocked, say); the username and password; every packet through it, or not)
    void StartRelay(const std::vector<NetAddress> &servers, const std::string &user, const std::string &password, bool only);
    bool RelayStarted() const {
        return client.Started();
    }
    bool RelayReady() const {
        return client.Ready();
    }
    bool RelayFailed() const {
        return client.Failed();
    }
    const std::string &RelayWhy() const {
        return client.Why();
    }
    std::string RelayAddress() const;                 // ("IP:PORT", "" until it has one)
    void Permit(const NetAddress &peer);              // (an address: its IP let through the relay)
    bool Through(const NetAddress &peer) const;       // (whether a packet to it goes through the relay)
    bool HeardThrough(const NetAddress &peer) const;  // (whether its packets came through the relay)
    bool HeardDirectly(const NetAddress &peer) const; // (... or straight to the game's socket)

private:
    UdpSocket raw;
    UdpSocket toServer; // (the relay's own socket, a new port each time: the host's is the same port each match, and a
                        // TURN server refuses a new allocation from the port of one still alive, 437)
    turn::Client client;
    NetAddress server;
    std::vector<NetAddress> servers; // (all of them; `server` the one asked now, servers[next - 1])
    size_t next = 0;
    std::string user, password;
    bool only = false, saidFailed = false;
    int wrapsSaid = 0, dataSaid = 0, directSaid = 0; // (NEOGECOMP_NET_DEBUG: the first packets through the relay, said)
    std::vector<NetAddress> direct, relayed; // (addresses heard directly, and through the relay)
    void Tick();
};

class Netplay {
public:
    static constexpr int kDefaultPort = 7845;
    // The packets' layout (2: each player's own autofire in the hello and the welcome); two copies must have the same
    // to play, and the lobby shows only matches of this one (the launcher asks with it too)
    static constexpr int kProtocol = 8; // (3: each packet of controls says the sender's Reset game, and how many have been done;
                                        // 4: sets (the host's online_first_to), kRematchBit, kRelay, and each side's own
                                        // input delay, the joining side's in the hello;
                                        // 5: spectators: kWatchHello, kWatchAck, kWatchControls, and a welcome that says
                                        // where a viewer begins;
                                        // 6: a Reset game's kind, the host's training session;
                                        // 7: events with the controls (the host's training options), kPauseBit;
                                        // 8: the host's spectators counted in its controls)
    // The number said to the introduction service for kProtocol, which lists a lobby's matches and a waiting room's
    // players by it (4000 and up, as the other toolkits' ranges: cps2recomp's under 100). The service is neogecomp's own
    // (kService), so its lobby and waiting room are its games' alone either way
    static constexpr int kLobbyProtocol = 4000 + kProtocol;
    // A bit of a player's controls that is never the board's (port/bindings.h's tool bits are not sent online): the
    // player has asked for a rematch after a won set. Both players' in a frame both have: the set starts again there
    static constexpr uint16_t kRematchBit = 1u << 14;
    // Another: the player's match menu is open (port/online.h). A frame in which either player's controls have it is not
    // run on the board, on both sides alike (and a viewer's, which has the same controls): the game stands still for both
    // while either is in the menu, as cps2recomp's pause
    static constexpr uint16_t kPauseBit = 1u << 13;
    static constexpr int kMostAhead = 8;   // frames run on guessed controls at most
    // The anchor is moved on, without a wrong guess, once it is this many frames behind (the frames since run again)
    static constexpr int kAnchorMost = 12;
    // ... and, with every frame before the newest confirmed, moved on to it when it is this many behind
    static constexpr int kAnchorEvery = 4;
    static constexpr int kInputs = 128;    // controls kept, each side's
    static constexpr int kHashEvery = 60;  // frames between the hashes compared
    static constexpr int kDefaultDelay = 2; // frames a player's own controls are held back (fewer rollbacks): each side its own
    // The introduction service (online/): a host gets a code from it, and a player joining by the code is told where
    // the host is, and the host where they are; the two then reach each other directly
    static constexpr const char *kService = "https://neogecomp-online.tmcleroy.workers.dev";
    static const char *Service() { // (NEOGECOMP_NET_SERVICE: another, for the checks: online/dev-service.mjs)
        const char *value = std::getenv("NEOGECOMP_NET_SERVICE");
        return value && *value ? value : kService;
    }

    // What --host, --join and the --net-* options asked for
    struct Settings {
        bool hosting = false;
        // (--watch CODE: a viewer of a running match, controlling no player; --net-spectators: hosting, viewers allowed)
        bool watching = false, spectators = false;
        std::string address; // (joining: the host's)
        int port = kDefaultPort;
        int delay = kDefaultDelay;
        std::string service = Service(); // (--net-service URL; "off": none, the host's address only)
        // (--net-relay on|only|off: 0 the relay the service offers, beside the direct addresses; 1 only the relay, every
        // packet through it (to try it); -1 none. NEOGECOMP_NET_RELAY="HOST:PORT[,HOST:PORT] USER PASSWORD": that
        // server, not the service's)
        int relay = 0;
        // (--net-forward on|off: the home router asked to forward a port to the game, by UPnP or NAT-PMP (portmap.h),
        // the address outside it made told with the rest)
        bool forward = true;
        std::string renewCode, renewSecret; // (hosting again after the other player left: the code they know, kept)
        bool listed = false;  // (--net-list) the match in the lobby: on the Online card's list of open matches
        std::string name;     // (--net-name) ... under this name
        // (--net-invite TO:FROM, --net-invite-name NAME) hosting: a player in the launcher's waiting room (online/)
        // invited to the match, by their id, from this player's (named `name`); the invited player's name, as said
        std::string invite, from, inviteName;
        std::string set; // (hosting, with invite: the match's set as the Set format's choice says it, "Casual", "FT3"...: the invitation shows it)
        // (an in-game menu's Host a match, as cps2recomp has; not in neogecomp's yet) hosting while the game is the
        // player's own, offline, features and all; when someone comes the match begins from the board's reset with the
        // match's (NetGame::MatchComing)
        bool solo = false;
        // (tests: each packet sent late by this many ms, give or take `jitter`, and this many in a hundred lost)
        int fakeLag = 0, fakeJitter = 0, fakeLoss = 0;
    };
    explicit Netplay(const Settings &settings) : settings(settings) {}
    ~Netplay(); // (the router's forward taken away)
    // The socket, the other side found and agreed with (blocks until then; false and `error` if it did not go)
    bool Connect(NetGame &game, std::string &error);
    // ... or a step at a time, for a window that shows the wait: Begin, then Waiting each tick until it is not 0 (1:
    // the match is on; -1: it did not go, as `error` says)
    bool Begin(NetGame &game, std::string &error);
    int Waiting(NetGame &game, std::string &error);
    std::string waiting; // what is being waited for ("Waiting for the other player...")
    std::string code;    // (hosting) the match's code, once the service has given one, as said ("K7Q-M2X")
    const std::string &Secret() const {
        return secret;
    }
    bool Hosting() const {
        return settings.hosting;
    }
    // This machine only watches the match (--watch): it plays no frame of its own, and runs the players' confirmed
    // controls as the host sends them. WatchStart is the match frame it began at
    bool Watching() const {
        return settings.watching;
    }
    uint64_t WatchStart() const {
        return watchStart;
    }
    // Hosting: how many viewers are connected now
    size_t Viewers() const {
        return viewers.size();
    }
    // The spectators watching the match: the host's own count, or as the host last said it in its controls
    int SpectatorCount() const {
        return settings.hosting ? static_cast<int>(viewers.size()) : spectatorsSaid;
    }
    // (hosting, --net-invite) the invited player had invited this one to the same game at about the same moment: the
    // code of their match, which this side joins instead of hosting its own (main.cpp); "" otherwise
    const std::string &Crossed() const {
        return crossed;
    }
    bool Listed() const {
        return settings.listed;
    }
    // (hosting, --net-invite) the invited player, by name, and what came of it: "" (waiting for them), "declined", or
    // "away" (they couldn't be given it: gone from the waiting room)
    const std::string &Invited() const {
        return settings.inviteName;
    }
    const std::string &Invitation() const {
        return invitation;
    }
    // (hosting) someone has come, and is being sent the game: the game waits for them now
    bool Found() const {
        return found;
    }
    // The time a packet takes there and back (ms; the frame's wait for it to be read taken off), and how long since the
    // other side was last heard
    int Ping() const;
    // How far the times there and back differ from the ping, on average (ms); and the last whole second's rollbacks:
    // how many, and the most frames one went back (the Network stats readout, port/online.h)
    int Jitter() const;
    void Rollbacks(int &count, int &most);
    // Whether the other side is reached through a relay (this side's or theirs): RELAY by the ping
    bool Relayed() const;
    // Whether this machine's router gives each place it sends to a port of its own (a "symmetric" or carrier-grade
    // NAT: two STUN servers saw two ports): then only the router's forward or the relay can reach it. -1: not known
    int StrictNetwork() const {
        return strict;
    }
    // This side's input delay (each player's own: --net-delay, the launcher's choice), and the other side's, as it said
    // in the hello or the welcome
    int Delay() const {
        return delay;
    }
    int TheirDelay() const {
        return theirDelay;
    }
    uint64_t Silent() const;
    // This side's player (0: player 1)
    int Local() const {
        return local;
    }
    // Each tick: what has come in, sent again what has not been taken; false if the next frame must wait (the
    // other side's controls are too far behind, or this side is ahead of the other in time)
    bool Ready();
    // The match's frames run so far (the newest's number)
    uint64_t Frames() const {
        return current;
    }
    // (tests: --net-hashes FILE) each confirmed frame's hash, a line each, as the frames become confirmed
    FILE *hashFile = nullptr;
    // (tests: --net-log FILE) every confirmed frame's controls, both players', and its hash (dearer: every frame hashed)
    FILE *controlsLog = nullptr;
    // The frame, with this side's player's controls: rollback first if a guess was wrong, then the frame itself
    // (`hold`, Early frame's: its controls are not sent until SendHeld, Amend may change them until then)
    void Frame(NetGame &game, uint16_t controls, bool hold = false);
    bool Amend(NetGame &game, uint16_t controls);
    void SendHeld();
    // Both players' controls as the newest shown frame ran with them (online run-ahead): false while watching or before the first
    bool ShownFrame(uint16_t players[2]) const;
    // Before the match's first frame, while the game runs frames of its own (the boot, run unseen on both sides): this
    // side's controls so far sent and the other side's taken, so neither thinks the other has gone
    void KeepAlive();
    // The set (first_to.h): its format (the host's online_first_to) and score, counted from the frames both sides have
    // the real controls for; each player's win streak (games won in a row, the set's rematches through); and the
    // rematches begun so far (each a set from 0-0 again: both players asked, kRematchBit)
    const FirstTo &Set() const {
        return set;
    }
    int Streak(int player) const {
        return streak[player & 1];
    }
    int Rematches() const {
        return rematches;
    }
    // Why the match is over ("" while it goes on); and whether that is a failure (a desync, the other side lost)
    std::string ended;
    bool failed = false;
    bool left = false, lost = false; // (... because the other side left, or went silent: a window waits for them again)
    // The match is over on this side: the other side is told
    void Leave();
    // A line on how it is going (ping, rollbacks), every few seconds, to stderr
    void Report(bool last = false);
    // The features each player has their own that change the controls the game is given (autofire, the Controls page:
    // runtime/board_settings.h): this side's are sent in the hello or the welcome, and the other side's come in it, so
    // both sides put each player's in the same way on the same frames (NetGame::Step's controls are as held). Theirs:
    // every feature's value, AllFeatures' order, 0 but these
    static bool PlayersOwn(const std::string &featureName);
    // Whether a feature is each player's own (what is shown or heard, this machine's, the controls'): one that is not
    // changes the game or is set for both (a replay file keeps those: port/main.cpp)
    static bool OwnFeature(const recomp::FeatureInfo &feature);
    const std::vector<int> &TheirFeatures() const {
        return theirFeatures;
    }
    // The two players' names (--net-name; the other's from the hello or the welcome), as the screen shows them: at
    // most kNameMost letters ("" for none given)
    static constexpr size_t kNameMost = 16;
    std::string Name(int player) const;
    // The chat (cps2recomp issue #196): a line said to the other player, straight to them (never through the service), sent
    // again until they have it; and the lines that have come from them since this was last asked, in order
    static constexpr size_t kChatMost = 60;
    void Say(const std::string &text);
    std::vector<std::string> TakeHeard();
    // Reset game, either player's (the match's menu): the board is made anew on both sides before the same frame, a few
    // frames on, so no rollback ever crosses it; both wait there for each other's controls. False if one is already
    // asked for (this player's or the other's: one reset does for both), or the match is over
    // kind: kResetGame (either player's), kResetTraining or kResetVersus (the host's only: a training session started
    // for both, or ended)
    static constexpr int kResetGame = 0, kResetTraining = 1, kResetVersus = 2;
    bool AskReset(int kind = kResetGame);
    // The resets done so far in the match, the player who asked for the last (0: player 1) and its kind
    int Resets() const {
        return static_cast<int>(epoch);
    }
    int ResetBy() const {
        return resetBy;
    }
    int ResetKind() const {
        return resetKind;
    }
    // In a training session (the last reset done was kResetTraining)
    bool Training() const {
        return resetKind == kResetTraining;
    }
    // An event: a line run on both sides before the same frame (this side's next frame its controls are for), as
    // cps2recomp's Netplay::Command ("set=training_health:1", the host's training option). Sent with the controls of that
    // frame, so it comes with them; one that comes for a frame run on a guess is a wrong guess, and the frames from it are
    // run again. Not a viewer's, and none in a viewer's game (a viewer runs the players' controls)
    void Command(const std::string &text) {
        if (!settings.watching && !text.empty() && text.size() <= 200 && commanded.size() < 16) {
            commanded.push_back(text);
        }
    }
    // The other player's menu is open (the newest of their controls that has come says so: kPauseBit)
    bool TheirPause() const {
        return remoteUpTo && (remoteInput[(remoteUpTo - 1) % kInputs] & kPauseBit);
    }

private:
    Settings settings;
    // Spectators (cps2recomp's, without its chat). A viewer is sent the game as it was at a frame whose earlier frames
    // all have both players' real controls, and then, in order, the real controls of every frame since, each in a
    // packet that says which frame it begins at and is sent again until the viewer says it has them. Its game then runs
    // as the players' do, with no guessing and no rollback, and every second's hash in the controls is compared with its
    // own. The viewers' packets never touch the players': their acknowledgements change nothing of the rollback.
    static constexpr size_t kWatchFrames = 4096;
    struct WatchInput {
        std::array<uint16_t, 2> players{};
        uint32_t hash = 0;  // (the game after the frame, on every kHashEvery'th frame: 0 for none)
        uint8_t reset = 0; // (the game was made anew before this frame: Reset game, its kind + 1; 0 none)
    };
    struct Viewer {
        NetAddress address;
        std::string token;
        std::string name;
        std::vector<uint8_t> welcome, state; // (made when the snapshot is: empty until then)
        uint32_t pieces = 0, start = 0, ack = 0;
        uint64_t heard = 0, sent = 0;
    };
    std::vector<Viewer> viewers;
    std::vector<std::pair<std::string, NetAddress>> invitedViewers; // (the service's: token and address of each)
    std::array<WatchInput, kWatchFrames> watchInputs{};
    std::map<uint64_t, uint8_t> watchResets; // (the frames a Reset game was done before, and its kind + 1)
    uint64_t watchStart = 0, watchUpTo = 0, watchSent = 0, watchAsked = 0;
    std::string watchToken;
    // (hosting: the game as it was at the anchor, kept for the viewers waiting for one, and the frame it is the game
    // before; its set's counts are had once that frame is confirmed: Frame)
    std::vector<uint8_t> watchRaw;
    uint64_t watchRawAt = 0;
    bool watchRawHeld = false;
    std::array<std::array<uint32_t, FirstTo::kSaved>, kInputs> setBefore{}; // (the set's counts before each confirmed frame)
    bool byeSaid = false;
    std::string guestName; // (a viewer: the second player's name, the host's being theirName)
    std::array<uint32_t, FirstTo::kSaved> watchSaved{}; // (a viewer: the set's counts as the host's welcome gave them)
    void WatchHello();                                  // (a viewer: its hello, once it has its token)
    void WatchPacket(const uint8_t *data, size_t size, const NetAddress &from);
    void WatchSend();
    void WatchService();
    void WatchSnapshot(NetGame &game);
    void WatchFinish(NetGame &game);
    void ByeViewers();
    bool NeedsSnapshot() const;
    void FrameWatching(NetGame &game);
    // (the set's count for a frame with both players' real controls: from the frame's result, and the rematch bits)
    void CountSet(uint64_t at, const FirstTo::Frame &result, uint16_t first, uint16_t second);
    // The welcome and the packed game for one machine: `raw` the game as it is to begin from. A viewer's welcome says
    // where it begins, the second player's name and own features, and the set's counts then
    void MakeWelcome(NetGame &game, const std::vector<uint8_t> &raw, bool forViewer, uint32_t start,
                     const std::array<uint32_t, FirstTo::kSaved> &saved, std::vector<uint8_t> &welcomeOut, std::vector<uint8_t> &packed,
                     size_t &rawSize);
    // (the set: begun as the match is on, both sides with the host's format; its result each frame, by the frame as
    // `used` is, and counted as the frames are confirmed)
    FirstTo set;
    std::array<int, 2> streak{};
    int rematches = 0;
    bool countsSets = false;
    std::array<FirstTo::Frame, kInputs> results{};
    void BeginSet(NetGame &game);
    RelaySocket socket;
    // (the handshake: the hello or the welcome, sent again until answered)
    std::vector<uint8_t> greeting;
    uint32_t build = 0;
    uint64_t began = 0, sent = 0;
    bool found = false; // (hosting: the other player has said hello)
    void Welcome(NetGame &game); // (hosting: the welcome, and the game as it is, for the one who has come)
    int joinPort = 0;
    void StartAt(int own, int theirs); // (each side's controls known from its own delay on: the frames before, none)
    // The game as the match begins: the host's, sent to the joining side in pieces (compressed), which it takes as
    // its own; so the two begin exactly alike, the first time and after a reconnect
    static constexpr size_t kChunk = 1024;
    std::vector<uint8_t> state;   // (compressed)
    size_t stateSize = 0;         // (as it was)
    uint32_t chunks = 0, chunksHad = 0; // its pieces, and how many the other side has (hosting) or this side has (joining)
    uint64_t chunkSent = 0;
    bool welcomed = false;        // (joining: the welcome has come, the state is coming)
    std::vector<bool> had;        // (joining: the pieces that have come)
    // The introduction (online/): this side's address as the internet sees it (asked of STUN servers, from the
    // socket the match uses), then the service asked for a code (hosting) or the host's addresses (joining by code),
    // then (hosting) asked until someone has joined; then each side sends to the other's addresses (a host's
    // packets open the way through its router for the other's hello)
    struct HttpAnswer {
        int status = 0; // (0: no answer)
        std::string body;
    };
    enum class Intro { Off, Stun, Asking, Polling, Done } intro = Intro::Off;
    std::string joinCode; // (joining by a code: it, as typed)
    std::future<std::vector<NetAddress>> stunLookup;
    std::vector<NetAddress> stunServers;
    std::array<uint8_t, 12> stunId{};
    uint64_t stunBegan = 0, stunSent = 0;
    std::string seenAs; // ("IP:PORT")
    // (each STUN server's answer, by stunServers' order: where it saw this socket's packets come from, "" until it
    // answers; and when the first came. Two that differ: a strict router, StrictNetwork)
    std::vector<std::string> stunSeen;
    uint64_t stunFirst = 0;
    int strict = -1;
    bool stunSaid = false; // (the network check's end said in the log)
    // (the relay: its server and credentials, asked of the service (GET /v1/relay) as STUN is; then the allocation,
    // waited for a moment before the addresses are said. Settings::relay)
    struct RelayGrant {
        bool ok = false;
        std::vector<NetAddress> servers;
        std::string where, user, password, why;
    };
    std::future<RelayGrant> relayLookup;
    bool relayAsked = false, relayTold = false, relaySaid = false;
    uint64_t relayAskedAt = 0, relayStartedAt = 0;
    uint64_t relayNoted = 0, relayHeard = 0; // (the last "through a relay" said to the other side, and heard from it: kRelay)
    // (the router's forward (portmap.h): asked for on another thread as the STUN servers are, waited for as long as
    // they are, and taken away as the match is over)
    std::future<portmap::Mapping> forwardLookup;
    portmap::Mapping forward;
    bool forwardTold = false;
    static constexpr uint64_t kRelayAfter = 3000; // (ms the direct ways are given before the relay's is tried too)
    uint64_t candidatesAt = 0; // (hosting: when the joining side's addresses were told)
    // (the match is on: the way the other side is reached, to the log; and once more if that changes, or the other
    // side says it reaches this one through its relay)
    std::string reachedSaid;
    void SayReached();
    std::future<HttpAnswer> asking, watchAsking;
    uint64_t askedAt = 0;
    uint64_t codeAt = 0; // (hosting: when the code was had, for how often it is asked about: Introduce)
    std::string secret;
    std::string invitation; // (hosting, --net-invite) what the service said came of it: Invitation()
    std::string crossed;    // (... "crossed": the code of the invited player's match to join instead: Crossed())
    int spectatorsSaid = 0; // (joining: the host's spectators, as its controls last said: SpectatorCount)
    std::vector<NetAddress> candidates; // the other side's addresses
    uint64_t punchedAt = 0;
    bool Introduce(uint64_t now, std::string &error);
    bool TakeStun(const uint8_t *data, int size, const NetAddress &from);
    // (hosting, waiting: a STUN server asked every 15 seconds, or the router forgets the port the other player is told;
    // when the answer is another address, `moved`: the service is told it, with the same code)
    NetAddress seenBy; // (the server seenAs is from)
    bool keeping = false, moved = false;
    uint64_t joinedAt = 0; // (hosting: when the service said someone joined)
    void AskStun(uint64_t now);
    void KeepOpen(uint64_t now);
    void Renew(); // (the same code asked for again)
    // (joining by a code) the host's packet came from an address the service didn't say: a strict router gives each
    // place it sends to a port of its own, so this is the port that reaches the host from here. The hello goes there too
    size_t learned = 0;
    void Punched(const NetAddress &from);
    std::string Addresses() const; // (this side's, as JSON)
    NetAddress peer;
    int local = 0, remote = 1;
    int delay = kDefaultDelay, theirDelay = kDefaultDelay;
    std::array<uint16_t, kInputs> localInput{}, remoteInput{};
    uint64_t localUpTo = 0;  // this side's controls are known for the frames before this
    uint64_t remoteUpTo = 0; // ... and the other side's (all of them before it)
    uint64_t remoteAck = 0;  // the other side has this side's controls for the frames before this
    // (events: each player's, by the frame they are run before; this side's waiting for its next frame; the earliest frame
    // an event of the other side's came for, to run again from)
    std::map<uint64_t, std::string> events[2];
    std::vector<std::string> commanded;
    uint64_t eventFrom = UINT64_MAX;
    uint64_t remoteFrame = 0; // the frame the other side was on, last heard
    // Each frame's: the other side's controls it was last run with, and the game after it then (when hashed)
    std::array<uint16_t, kInputs> used{};
    std::array<uint32_t, kInputs> hashes{};
    uint64_t confirmed = 0;  // the frames before this were run with the other side's real controls
    uint64_t current = 0;    // the frame running now (the match's: 0 its first)
    uint64_t anchor = 0;     // the game is kept as it was before this frame (NetGame::Keep, in anchorAt)
    bool anchored = false;
    int anchorAt = 0;
    // The next anchor: the game kept before the newest frame while its guesses are still to be found right or wrong
    // (in the other place): right, and it is the anchor; wrong, and it is let go
    uint64_t next = 0;
    bool nextOn = false;
    std::string gameId, gameTitle;
    double frameSeconds = 1 / 60.0;
    int mostAhead = kMostAhead;
    std::map<uint64_t, uint32_t> ourHashes, theirHashes;
    uint64_t lastHashFrame = 0; uint32_t lastHash = 0; // (ours, sent with every packet)
    // Keeping time with the other side: how far ahead of it this side is (frames, averaged), and its own idea
    double ahead = 0, theirAhead = 0;
    int waitTicks = 0;
    uint64_t waitedAt = UINT64_MAX;
    // (ping)
    uint32_t echo = 0;       // the other side's time on its last packet
    uint64_t echoAt = 0;     // ... and when it came, ours
    double ping = 0, jitter = 0;
    uint64_t lastHeard = 0;  // (ms)
    // (for the report)
    uint64_t rollbacks = 0, rerun = 0, waits = 0, lastReport = 0, reportedRollbacks = 0, anchors = 0, frames = 0;
    int mostRerun = 0;
    uint64_t rollbackSecond = 0;             // (Rollbacks: the second counted, its rollbacks and their most frames,
    int rollbackCount = 0, rollbackMost = 0; //  and the last whole second's)
    int rollbackLastCount = 0, rollbackLastMost = 0;
    void RollbackSecond(uint64_t now);
    double rerunSeconds = 0, anchorSeconds = 0, shownSeconds = 0;
    uint64_t frontAnchors = 0; // (the time the frames run again, the anchors and the shown frames took)
    double worst = 0;  // the longest a frame took, its rollback with it (seconds)
    uint64_t over = 0; // ... and how many took longer than a frame's time

    // (tests: packets held back, and when they go)
    struct Late { uint64_t due; NetAddress to; std::vector<uint8_t> data; };
    std::deque<Late> late;
    uint64_t random = 0x2545F4914F6CDD1Dull;

    // Reset game: the frame this side asked for it to be done before, and the other side's (0: none; theirs is kept only
    // when it was asked in the same epoch, the resets done so far), the player who asked for the one done last
    uint32_t epoch = 0;
    uint64_t mineResetAt = 0, theirResetAt = 0;
    int mineResetKind = 0, theirResetKind = 0;
    int resetBy = 0, resetKind = 0;
    uint64_t ResetAt() const; // (the frame the next reset is before: the sooner of the two asked, 0 for none)
    std::string theirName; // (the other player's, as it came)
    std::vector<int> theirFeatures; // (PlayersOwn: the other player's, as they came)
    std::string OwnFeaturesText(NetGame &game) const;
    void TakeTheirFeatures(const std::string &text);
    // (the chat: the lines said that the other side hasn't said it has, by number, and when they were last sent; the
    // number of lines heard, all before it, and those not taken yet)
    std::deque<std::pair<uint32_t, std::string>> unheard;
    uint32_t said = 0, heardUpTo = 0;
    uint64_t saidAt = 0;
    std::vector<std::string> heard;
    void SendChat(uint64_t now);

    // Early frame (port/early_frame.h): controls held back until settled, and the newest shown frame's controls (online run-ahead)
    bool holding = false;
    std::array<uint16_t, 2> shownWith{};
    bool shownRan = false;

    void Send(const std::vector<uint8_t> &packet);
    void SendTo(const NetAddress &to, const std::vector<uint8_t> &packet);
    void SendInputs();
    void Pump();
    void Take(const uint8_t *data, size_t size);
    void Run(NetGame &game, uint64_t at, bool drawing);
    void Compare();
};

} // namespace port
