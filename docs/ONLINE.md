# Online play

Two players, each on their own machine, play a game's two-player mode together, with **rollback** netcode. It is
cps2recomp's online play (its `port/netplay.*`, and a copy of its introduction service, `online/`), made for these games
and their boards.

## Starting a match

Each player needs the game and its ROM set, and the same version of Neogecomp (the launcher shows it at the top of
the sidebar). The launcher's **Online** page has it all, as in the user's other ports:

- **Open matches**: the matches other players are hosting in the lobby, in every game, each with **Join**. A match in a
  game whose ROM set you haven't added is greyed, with **Add…** to add it.
- **Watch**: a running match whose host allows viewers shows **Watch** where it would show Join ([watching](#watching-a-match)).
- **Join with a code**: type the code a host gave you and press **Join**. The launcher starts the game the match is in.
- **Host a match**: choose a game and press **Host**, with **Allow spectators** (on unless you switch it off) letting
  others watch the match once it is under way, with the match's **Set format** (Casual, FT3, FT5, FT10) under
  it ([sets](#sets-first-to-three-five-or-ten)). The game shows the match's code to give the other player. If
  you've set **Your name**, the match is also listed in the lobby under it until someone joins; without a name, only
  those you give the code to can join.
- **Waiting room**: the other players whose Online page is open now, under their names. **Invite** one to a match in
  any game: your game starts and hosts, and they see the invitation on their Online page, naming you, the game and the
  match's set (a casual match, or a first-to-3, 5 or 10 set: your **Set format**), with **Accept** and **Decline**. If
  you both press Invite on each other for the same game at about the same moment, the second one's game joins the
  first one's match instead of hosting its own, so the two connect.

Each game's own page has the same in its **Online** card. Nothing needs setting up on either router. The host is player
1.

**Hosting from the game**: the in-game menu's **Online** page has **Host a match**. The game goes on as you play it (the
menu, the training tools, save states), with "HOSTING  CODE K7Q-M2X" at the bottom of the picture: the code to give the
other player (and "IN THE LOBBY" when you have a name on the launcher's Online page, so it's listed there too). When
someone joins, the game starts over for the match, as a match hosted from the launcher does: from the board's power-on
(straight to the title if you have that), with your battery RAM and Game page; your training tools are off for it. The same
row, now **Stop hosting**, takes the code back. After the match (the match's menu's **Leave the match**, or the other
player leaving), your game goes on alone from where the match was, with your own features again; if the other player left or
dropped, you're still hosting with the same code.

From a terminal:

```sh
kof97 --roms ROMS --host                 # the host: shows a code, waits for the other player (ROMS: your sets' folder)
kof97 --roms ROMS --join CODE            # the other player: the host's code (or address)
kof97 --roms ROMS --host 7900            # ... on another UDP port
kof97 --roms ROMS --join 192.0.2.20:7900 # ... or by address and port
```

```sh
kof97 --roms ROMS --host --net-spectators   # ... and let viewers watch the running match
kof97 --roms ROMS --watch CODE              # watch a running match (CODE, or the host's address when it runs
                                            # with --net-service off)
```

Other options: `--net-name NAME` (shown to the other player), `--net-list` (the match in the lobby), `--net-delay N`
(this player's own input delay, 0 to 8, hosting or joining: the launcher's Online page passes its choice), `--net-service
URL|off` (another introduction service, or none: addresses only; `NEOGECOMP_NET_SERVICE` too), `--net-relay on|only|off`
(the relay as the last resort, the default; every packet through it, to try it; none), `--net-forward on|off` (the
router asked to forward a port, the default; not asked), `--features online_first_to=1|2|3` (the host's set: FT3, FT5,
FT10), `--net-port N` (the UDP port a host uses), `--net-menu-host FRAME` (the menu's Host a match chosen at that frame:
tests), `--net-rematch` (a rematch asked as soon as a set is won: tests).

## How it connects

The two games are introduced by Neogecomp's own small service (`online/`, a copy of cps2recomp's: a Cloudflare
Worker, neogecomp-online.tmcleroy.workers.dev), which tells each where the other can be reached; they then connect
straight to each other, and none of the match goes through it. A code lasts 30 minutes and is good for one match. The
lobby lists only matches of the same protocol (`Netplay::kLobbyProtocol`, 4000 and up), each with a guess of its ping
("Ping ~40 ms", from how far apart Cloudflare places the two players' cities; nobody's place is ever sent to anyone).
A game says its id (`kof97`, from game.cfg), its title and its version with it.

Connecting is cps2recomp's, so a match connects where Fightcade's does:

- **Hole punching**: each game asks two STUN servers where the internet sees it, and tells the other side that and its
  home network's addresses; each sends to all of the other's, and the first that answers is the match's. The two
  servers' answers are compared: a router that gives each place its own port (a "strict", symmetric or carrier-grade
  NAT) is said in the log and on the waiting screen.
- **The router's port forward, made by the game**: hosting or joining by code, each game asks its home router to
  forward a port to it, by UPnP or NAT-PMP (most home routers have one on), and the other player is told that address
  too. Nothing is set in the router's settings, and the forward is taken away when the match is over. The log says
  whether the router made it (`online: the router forwards a port`) or why not. `--net-forward off` doesn't ask.
- **The relay, the last resort**: each game also asks the service for a relay (a TURN server's address of its own, on
  Cloudflare's TURN service) and tells it last. Only a side heard through nothing else is answered through it, and a
  waiting host punches from it too after three seconds with nobody; then the ping says RELAY. The service needs the
  TURN key's two secrets (`TURN_KEY_ID`, `TURN_KEY_API_TOKEN`, online/README.md) for this; without them it answers
  that it has no relay and matches connect the other ways only.
- **Whichever of the two hosts**: a joining game also answers the port it hears the host from, for a strict router on
  the host's side, and a waiting host keeps its port open and tells the service when its address changes.

The log says which way each side reached the other (`online: the other side is reached directly, at an internet
address the service gave; ...`).

**Joining by address** works without the service: on a home network, the host's own address (the Online card lists
it); over the internet, the host's public address with UDP port 7845 forwarded to it; or a VPN such as Tailscale.

## In a match

- **Each player presses Start to come in**, as at the arcade: the first to press plays alone until the other presses
  theirs. "PRESS START TO JOIN" shows until you have.
- **Each player plays with their own player 1 controls** (keys and player 1's gamepad: the launcher's Controllers page says which), and sees the game as their own
  settings have it (the Display page: the screen's turn, the scaling), and hears it as theirs have it (the Sound
  page's Sound filter).
- **The host's game is the match's**: the match begins at the board's power-on with the host's battery RAM (the game's
  own settings: difficulty, rounds, time, the BIOS's soft DIPs, with the host's Board page put in over them) and the
  host's Game page (free play).
  With the Game page's **Start** at **Straight to the title** (as it is unless the host changed it), both sides run
  the boot unseen, with no controls, from that same power-on before the match's first frame, so the match begins at
  the title. The two are alike because they run the same frames from the same state with the same (no) controls; the
  game is sent at power-on, not at the title. Each side's
  controls go on being sent while it runs the boot, so a slower machine's few seconds of it aren't taken for a drop.
  The other player's own battery RAM is left as it was: nothing of the match is written into it.
- **Autofire is each player's own** (the launcher's Controllers page): each side tells the other its own in the hello or the
  welcome, sends its controls as held, and both sides put each player's autofire in the same way, by the board's frame
  number, as the frame is run (rollback's frames too). Held buttons stay held in what is sent, so the other side's
  guesses of them stay right and autofire costs no rollbacks.
- **Off in a match, on both sides**: the training tools that change the game (the dummy, the practice point and its
  replay, rewind, fast forward; the training mode's own settings are the host's, for a training session: below), run-ahead and the input lag readout, the in-game menu, save
  states, pause and the speed. What is only drawn over the picture stays each player's own: the input display, the
  speed readout and the hit boxes.
- **On screen**: both players' names at the bottom, each on their side (**Hide names** hides them), with a **win
  streak** of two or more games in a row ("STREAK 3"; **Hide win streak** hides it), the set's score at the top, the
  ping between them ("PING 42 MS", "RELAY" after it when the match goes through a relay), and the input delay too if
  you like ("DELAY 2", or "DELAY 2/3" when the other player's is not yours). Each is a switch on the launcher's Online
  page. "WAITING FOR THE OTHER PLAYER" shows if their game goes quiet for a moment. **Network stats** (off unless
  chosen, in the launcher's Online page or the in-game menu) adds small text at the top right, as Fightcade has it: the
  ping and its jitter, each player's input delay, and the last whole second's rollbacks ("ROLLBACK 2F 3/S": three, the
  longest two frames back).
- **Input delay is each player's own** (the launcher's Online page, under Host; `--net-delay`): each side's controls
  are held back by its own, and each tells the other its own in the hello or the welcome.
- **Chat**: press T (or a gamepad's right stick click), type a line and press Enter (Esc puts it away). The last few
  lines show at the bottom left for a few seconds. It goes straight from one game to the other. While you type, the
  keyboard is the chat's; a gamepad still plays.
- **The match's menu**: Esc (or F1, a gamepad's menu button as the launcher's Menu button has it, or Start and Select
  together, always), pressed twice (the first press says PRESS AGAIN FOR THE MENU), opens it over the game, as
  cps2recomp's. While either player's is open the game stands still for both (a bit in that player's controls,
  `Netplay::kPauseBit`, so both games, and a viewer's, stop at the same frame), and the other player sees "ANN is
  changing their settings". It is the in-game menu's look, chosen in
  with the arrows, the d-pad or the stick, A or Enter, B or Backspace, and the mouse. Esc closes it. Along its top
  **Mute** and **Leave the match**; its **Match** tab has **Back to Versus** for the host in a session, **Rematch** once a
  set is won, and **Reset game**: the board started again for both
  players, from the title, for a game that got stuck. Either player may reset; the chat says who did. Both games reset a
  few frames on, at the same frame, so a rollback never crosses it (F3 is the board's service switch here, so it is not
  used). Its **Training** tab, in a fighting game, has the host's **Start** (and **Back to Versus**) and the
  training session's options for both: the clock, health and power refills, the combo readout, input history, frame
  data, frame meter and hit boxes. The host changes them, each change an event sent with the controls
  (`Netplay::Command`, as cps2recomp's) and taken by both games at the same frame (a rollback runs it again alike); the
  other player sees them as the host has them. The input display stays each player's own. Its **Network stats** tab has this player's own readouts (the network stats, the ping, the input delay).
- **Over the match**, as cps2recomp has it, in its small letters: the two names with the set's score between them at the
  top in the middle (TRAINING there in a session), a win streak at its player's side, the network stats at the top
  right, and the ping and delay at the bottom in the middle.
- **Coming back after a drop**: if the other player's game closes or their connection drops, the host's game waits for
  them again with the same code; a joining player whose connection dropped is taken back to the host by itself. The
  two then begin again from the board's power-on.

## Training online

The host of a match can start a **training session** for both players: the match's menu's **Training** tab, **Start**. The
board starts again on both machines at the same frame and is run on, unseen, to the first choice of a two-player match
(a few seconds: the game's start-up and How to play, as the Training mode page's **Start training** does offline). Then
each player chooses their own team or fighter with their own controls, and the fight has the training mode's rules: the
clock stops, life refills after each combo (or stays full) and power stays full, as the host's **Training mode** page
has them. The host's displays are on both screens too: the combo readout, input history, frame data and the frame
meter. There is no dummy: player 2 is the other player. "TRAINING" takes the set's score's place at the top, and no
games are counted for the set. The menu's **Back to Versus** goes back to versus: the board starts again from the title for both, as
**Reset game** does (R in the same question, either player's, also ends the session). The chat says who started or
ended it. Viewers see the session as the players do. Both players need a version with protocol 6.

## Watching a match

Anyone with the same game, ROM set and version can watch a running match from the lobby's **Watch** button, or with
`--watch CODE`, and controls no one. The lobby lists a match as watchable once it has begun, when its host has **Allow
spectators** on (`--net-spectators`; the in-game menu's Host a match follows the launcher's choice). Up to eight watch
one match.

- **What is sent**: the host sends a viewer the game as it was a few frames back (the anchor: every frame before it has
  both players' real controls, so it is the game as the players have it, compressed), then the real controls of every
  frame since, in order, as they are confirmed. A viewer runs the game on those, as the players' games run: no
  guessing, no rollback, the same Reset games and rematches at the same frames. It is a fraction of a second behind the
  players, and the sets' score and win streaks are counted as the players' games count them.
- **Checked**: the controls carry the game's hash every second, and the viewer's game must be the same; if it ever
  isn't, watching stops and says so.
- **The players are untouched**: a viewer's packets never change what a player's game waits for or rolls back to. A
  viewer that is silent for 10 seconds, or falls far behind, is let go; the match goes on. The host's game says "N
  SPECTATORS" at the top right, and the host's controls carry the count, so the players see it too (protocol 8).
- **On the viewer's screen**: both players' names and win streaks, the set's score and its winner, and "SPECTATING";
  Esc asks **Stop watching?**. There is no chat, no ping and no menu.
- **Chat**: not for viewers (cps2recomp's has one).
- **Version**: a viewer must have the players' game build and version, as a joining player must.
- **The service**: the host's game tells the service it allows viewers and, while the match is on, asks every 2 seconds
  who wants to watch; a viewer asks `/v1/watch/CODE` and is given the host's addresses and a token, and the host lets
  in only viewers the service named. Viewers connect directly, as players do (no relay for them).

## Sets: first to three, five or ten

The host's **Set format** (the launcher's Online page, under Host: **Casual**, the default, **FT3**, **FT5** or
**FT10**) is the match's. A strip at the top shows the score (`2  FT3  1`; in Casual, `2  -  1`, with no end to it). A
game counts when one player beats the other in versus play: the game itself says so, as every Neo Geo game keeps each
player's mode where the BIOS reads it (playing, offered the continue, game over): a game is won when one player's side
leaves play while the other's plays on. Not a draw, not a fight with the computer, and only once both sides have the
real controls for it (a guess that a rollback replaced never counts), so the two sides' scores are always the same
without a word between them.

When a side reaches the target, its winner is shown ("HOST WINS THE FT3 SET 3-1") and the game goes on. The match's
menu then has **Rematch**: once both players have chosen it, the set starts again from 0-0, at the
same frame on both sides (the choice goes with each player's controls, `Netplay::kRematchBit`, and the frame both have
it in is the rematch's). Leaving instead ends the match as ever. The win streaks go on through rematches; a dropped
connection starts the score and the streaks over.

## How rollback works here

Each side runs the whole game with both players' controls: its own player's held back 2 frames (`--net-delay`), the
other's guessed (as they last were) until they come. When a guess was wrong, the game is put back and run on again
with the real ones, unseen and unheard, in the time of one frame. Up to 8 frames are guessed; past that the game waits
for the other side.

The game is kept the way run-ahead keeps it (`port/hw_*.h`), made exact for this:

- **The board**: its whole state, the 68000's and the Z80's RAM and registers, the video's memory, the battery RAM,
  the clock and the sound chip's state (`NeoGeo::Serialize`, about 350 KB). Unlike run-ahead's frames, the frames run
  again run the sound chip too, so a game that reads it sees what it saw the first time; their samples are dropped,
  and only the newest frame's are played. The sound already heard of a frame later found wrong is not taken back.
- **The picture** is made afresh each frame from the board's state, so the frames run again make none; only the
  newest frame is shown.
- **Two moments are kept, never more**: the **anchor**, the game before the first frame whose other player's
  controls are still guessed, and the **next anchor**, kept at the newest frame while its guesses are still to be found
  right or wrong. When they are found right it becomes the anchor; when one is found wrong, the game goes back to the
  anchor and runs the frames since again. With every frame confirmed (a home network: the other player's controls
  come within the 2 frames of delay) nothing is run again.

A Neo Geo frame is cheap to run again: the board runs several times faster than real time on one core (some 500
frames a second on the interpreters alone on an Apple silicon Mac, more with the translated code), so a rollback of
several frames fits within one of the board's.

## Checked against each other

Every second each side sends the other a fingerprint of the game as it was after a frame both have the real controls
for (the board's state hash: main RAM, the 68000's registers and clock, the video's memory and palette, the battery
RAM and the sound side).
If they ever differ, the match stops and says so (a desync, which should not happen).

`tools/check_online.sh ROMS [GAME...]` plays two copies on one machine against each other with made-up controls (each
presses Start now and then and moves about at random with the buttons pressed), packets sent late and lost if asked
(`FAKE=LAG:JITTER:LOSS`), and checks every second's hashes are alike, line for line (`LOG=1`: every frame's controls
and hash, each side's, to find the first frame two games part at). `--rollback-test` checks the keeping alone, in one
copy: every frame is run first with other controls and put back, and the game must end as a run without it does.

`tests/netplay_watch_test.cpp` (`ninja netplay-watch-test`; CI runs it) checks spectating in one process, with no game
data: a host and a guest play a made-up game over loopback UDP with lag, jitter and lost packets (`netplay-watch-test LAG
JITTER LOSS`), with a set won, a rematch and a Reset game on the way, and viewers come in early and late: each viewer's
game hash and controls must be the host's at every frame it ran, its set's score the host's, and a viewer with another
build is turned away. `tools/check_watch.sh ROMS [GAME...]` does it with three copies of a real game (a host, a guest
and a viewer that joins by address once the match is under way).

`HOSTMENU=1` has the host choose the menu's Host a match a few frames in and play alone until the other copy joins
it (the menu's way into a match, the game made anew when they come).

The game as a match begins (sent from the host to the other player, compressed) is the board's whole state at
power-on: about 350 KB, less as sent.
