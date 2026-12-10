# Features

Every feature is a switch of its own, on the launcher's Features page and in the in-game menu. With every feature off
a game runs exactly as the board runs it. `<id> --list-features` (for example `kof97 --list-features`) prints them all
with their descriptions. Online, the host's choices of the ones that change play are the match's.

| Group | Features |
| --- | --- |
| Game | Free play, Start in (Training), Run-ahead, Processor between frames, Countdown after the menu, Start (straight to the title) |
| Training mode | Clock runs, Health refills, Power refills, Combo readout, Input history, Frame data, Frame meter, Practice point, Rewind, Fast forward, Input display |
| Dummy | Dummy does, Coin records and replays, Recording slot, Recording starts, Replays start, Guards, Answers with the recording, Answers now and then |
| Hit boxes | Hurt, attack, guard, push, throw and throwable boxes, projectiles' hurt boxes and attacks |
| Replays | Keep my matches; the replay viewer's controls bar, hit boxes, input display and history, frame data and meter, combo readout |
| Display | Screen, Scaling, Shader (RetroArch's), Scanline direction, Aspect (4:3 or square pixels), Renderer (GPU or software), Full screen as, Input lag readout, FPS counter, Speed readout, Overlay opacity |
| Arcade monitor | CRT output and CRT screen (a 15 kHz monitor at the board's own rate) |
| Sound | Sound filter |
| Online | Ping, Input delay, Network stats, Hide names, Set format (first to 3, 5 or 10), Hide win streak |
| Video | Video size, Replay length |
| Scene export | Clip length |

Online play: [ONLINE.md](ONLINE.md).

## Video recording

- **Record video** (the in-game menu's Capture tab, or Alt+F12; again to stop): what you play and hear, saved as an MP4
  (H.264 and AAC) in `videos/` beside your saves. The picture is as it is shown, the training mode's readouts and all,
  each of the board's pixels a sharp block at 3 times the board's lines (Video size: 2 or 4 times, or 1080 lines). The
  video's time is the game's: stopped or in the menu nothing is recorded, and slowed or sped up it plays at the game's
  own speed.
- **Save replay** (Alt+Shift+F12): the last 30 seconds of play (Replay length: 10 or 60, or off) saved as a video after
  they happen, with no recording started. The last seconds are kept all the while; the video is made beside the game
  in a few seconds while you play on. Not online.
- **Export** a kept match from the launcher's **Tools** tab: the match made into an MP4 of the game alone, with none of
  the replay viewer's bar or readouts in it.

## Network stats

In an online match, **Network stats** (the Online page) puts small text at the top right, as Fightcade has it: the ping
and its jitter (how much the time there and back varies), each player's input delay, and the last second's rollbacks
(how many, and the most frames one went back). Off unless chosen.

## Everything else

The smaller things the README leaves out:

- **Start up card** (the launcher's Settings): for a computer that does nothing but play. The launcher opens when you
  sign in, full screen, straight into a game you choose, and the in-game menu's System tab can restart or shut the
  computer down, so a pad or a stick is all it needs.
- **Portable mode**: a `portable.txt` beside the launcher keeps every setting, save and replay in a `user` folder
  beside it, for a copy on a drive you carry.
- **Updates**: the launcher says when a newer release is out and updates itself.
- **CRT output on Windows** makes the CRT's mode as the game starts, with Switchres (as GroovyMAME does): CRT Emudriver
  is all it needs, no modes to install. **CRT picture** (the Arcade monitor page, Windows) moves and sizes the picture on
  the CRT with a test grid.
- **Full screen as**: real full screen, or a borderless window over the whole screen.
- **Readouts**: the input lag readout (how many frames a press takes to show, and the port's own time), an FPS
  counter, and the speed readout (the game's own slowdown, and how long this machine takes a frame).
- **Side art**: the game's own pictures (its title screen, a stage's card) in the space the picture leaves on a wide
  screen, and **Export pictures** (the Capture tab) writes them as PNG files.
- **Covers or title screens** on the launcher's grid (Filter & Sort > Pictures), and **Title screens** in its Tools tab,
  made from your own ROM sets.
- **Replay slots** (the Capture tab): your own play recorded by hand and played back exactly, from now or from power-on,
  in up to 99 slots, beside the matches that are kept by themselves.
- **Screenshots** with F12, into `screenshots/` beside your saves.
- **Set up buttons** (the Game page): a picture of an AES control panel lights each button in turn; press the one you
  want for it on your own stick, whatever it is labelled.
- **Autofire** per button and **Rapid shot** (the Controls page).
- **Screen**: the picture turned for a monitor on its side, and the menu and readouts turned with it (Menu orientation).
- **Processor between frames**: the processor kept busy between frames (Full) for the most speed, busy only just
  before each frame (Light) to give back battery life on a Steam Deck, or left to rest (Off).
- **Countdown after the menu**: up to 5 seconds, counted down over the picture, to get your hands back on the stick
  before play resumes.
- **Add to Steam** on Linux (the Steam Deck and Steam Machine): a game's launcher page puts it in Steam's library.
