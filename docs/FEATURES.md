# Features

Every feature is a switch of its own, on the launcher's Features page and in the in-game menu. With every feature off
a game runs exactly as the board runs it. `<id> --list-features` (for example `kof97 --list-features`) prints them all
with their descriptions. Online, the host's choices of the ones that change play are the match's.

| Group | Features |
| --- | --- |
| Game | Free play, Secret characters, Start in (Training), Run-ahead, Processor between frames, Countdown after the menu, Start (straight to the title) |
| Training mode | Clock runs, Health refills, Power refills, Combo readout, Input history, Frame data, Frame meter, Practice point, Rewind, Fast forward, Input display |
| Dummy | Dummy does, Coin records and replays, Recording slot, Recording starts, Replays start, Guards, Answers with the recording, Answers now and then |
| Stage | Stages from (another game, or any at random), Stage, Stage music |
| Hit boxes | Hurt, attack, guard, push, throw and throwable boxes, projectiles' hurt boxes and attacks |
| Cheats | Those of your own files, MAME's and FinalBurn Neo's: [CHEATS.md](CHEATS.md) (and the game's own, in the games that are not fighting games) |
| Replays | Keep my matches; the replay viewer's controls bar, hit boxes, input display and history, frame data and meter, combo readout |
| Display | Screen, Scaling, Shader (RetroArch's), Scanline direction, Aspect (4:3 or square pixels), Renderer (GPU or software), Full screen as, VSync, Input lag readout, FPS counter, Speed readout, Overlay opacity, Overlay text |
| Arcade monitor | CRT output and CRT screen (a 15 kHz monitor at the board's own rate) |
| Sound | Sound filter |
| Online | Ping, Input delay, Network stats, Hide names, Set format (first to 3, 5 or 10), Hide win streak |
| Video | Video size, Replay length |
| Colour editor (42 fighting games) | Start, Show palettes folder, Load colour files again |
| Model viewer | Character, Background, Size, Animation, Play all, Speed, Repeat after, Panel, Export size, SVG pictures too |
| Scene export | View in 3D, Play in 3D, Clip length |

Online play: [ONLINE.md](ONLINE.md).

## Secret characters

One switch on the launcher's page for every game (and on each game's Game page): the characters a game hides behind a
code at its select screen, or keeps for its home console version, are there to choose from the start, let in by the
game's own code. Off again, they go back to hidden. Online, the host's choice is the match's.

| Game | Who |
| --- | --- |
| The King of Fighters '95 | Saisyu Kusanagi, Omega Rugal |
| The King of Fighters '96 | Chizuru Kagura, Goenitz |
| The King of Fighters '97 | Orochi Iori, Orochi Leona, Orochi Yashiro, Orochi Shermie, Orochi Chris |
| The King of Fighters '98 | Omega Rugal: hold Start while choosing Rugal |
| The King of Fighters '99 | Kyo Kusanagi, Iori Yagami |
| The King of Fighters 2000 | Kula Diamond: below the question mark |
| The King of Fighters 2002 | Rugal: behind the timer (no picture), down from the third face of the third row |
| SNK vs. Capcom: SVC Chaos | Geese, Mars People, Goenitz, Athena, Orochi Iori, Serious Mr. Karate, Zero, Demitri, Dan, Red Arremer, Violent Ken, Shin Akuma: in the empty middle (no pictures), inward from either side's faces |
| Fatal Fury Special | Ryo Sakazaki: the last face of the second row |
| Garou: Mark of the Wolves | Grant, Kain R. Heinlein: past either end of the row |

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

## Stages from other games

The in-game menu's **Stage** tab: fight on a stage of another Neo Geo fighting game, moving as it moves there, its people and
its music with it. **Stages from** is the game, or any at random; **Stage** is which of its stages, or another in each match. Every
fighting game has it and gives its stages to the others; the hacks have it too, with the stages
of every game but the one they are made from, whose stages they have already. (Not Legend of Success Joe:
its chapters are fought one player at a time, with no match on a stage of one's choosing.)

- It needs that game's own ROM set. The launcher passes on the sets you have chosen for its other games; a set in the same
  folder as this game's is found too. A game whose set is not there is not in the list.
- The other game is made ready while you play, a few seconds the first time. Until it is, the match is on its own stage.
- **Stage music**: the stage's own, or this game's as ever. A change in the middle of a fight may be heard only from the next
  piece of music.
- Only the picture and the music change. The walls, the fight, replays and save states are the game's own, and online each
  player sees the stage they chose. Where the other stage is lower than this game's camera goes, its top is mirrored.

## Model viewer

**Alternative modes, Model viewer** (the fighting games): one character by itself, on any stage or on white, black, grey or
green, from a quarter of its own size to 25 times. Everything is on a panel beside the character, worked with player 1's
controls:

| Control | What it does |
| --- | --- |
| Up, Down | Choose a row: Character, Background, Size, Animation, Frame, Play all, Speed, Repeat after, Save picture, Save animation |
| Left, Right | Change it (hold to go faster); on Frame, stop and step a frame |
| A | Pause and play; on a Save row, save |
| B held, and the stick | Move the view |
| C | Put the view and the character back in the middle |
| D | Put the panel away; the stick then goes through the animations and the sizes |
| Start | Play as the character, and back |

A choice that is not as it is to begin with has its value in yellow. The bar under the rows is the animation's frames, each as wide as the time it is shown for.

**Save picture** saves the character as shown, on a see-through background, as a PNG. **Save animation** makes a folder of
the animation: each frame as a PNG, a sheet of them all, a looping animated PNG and GIF with the game's own timing (at the
viewer's Speed), and `animation.json` (each frame's time in sixtieths of a second, and where the character stands). They go
in `exports/` beside your saves. The menu's **Export** page has their size (1x to 16x), SVG copies, and Show pictures folder.

## Colour editor

**Alternative modes, Colour editor**: the model viewer with a panel to change the character's colours, each button's set apart. In
Aggressors of Dark Kombat, Art of Fighting 1 to 3, Breakers and Breakers Revenge, Fatal Fury 1 to 3 and Special, Garou: Mark of
the Wolves, Karnov's Revenge, The King of Fighters '94 to 2003, The Last Blade 1 and 2, Power Instinct Matrimelee, Rage of the
Dragons, Real Bout Fatal Fury, Special and 2, Samurai Shodown I to V and V Special, SVC Chaos, Waku Waku 7, and World Heroes 1, 2,
2 Jet and Perfect.

A character has a set for each button in most of them, and otherwise what the game has: The Last Blade 2 by style, Samurai Shodown
III and IV by technique, Fatal Fury 2, 3 and Special and Real Bout by player, 1 or 2; in SVC Chaos A and C give the first, B and D
the second; Aggressors, Fatal Fury and World Heroes 1, 2 and 2 Jet have one. Some sets are ones no button of the select screen
gives, as two of KOF '97's four.

Three pages, which D goes through:

- **Fighter**: the character, the button whose colours they are, the background, the size, and the animation.
- **Colours**: the part (the body, or one of the effects: the character then does the move that has it), the colour, how much
  changes with it (**This colour**, **Its shades**, **Whole part** or **Everything**), and sliders for hue, saturation and
  brightness, or red, green and blue. What a change reaches is underlined, and blinks on the character as it is chosen.
  **Locked** colours are changed by nothing.
- **Set**: presets, random colours, undo and redo, copy and paste, the game's colours back, and Save picture.

| Control | What it does |
| --- | --- |
| Stick | Choose a row and change it (hold to go faster) |
| A | On Colours, point at a colour on the character with the stick, and A to take it; elsewhere, do what the row says |
| B | Undo; held, the stick moves the view |
| C held | The game's own colours, to compare |
| D | The next page; after the last, the panel is away |
| Start | Try them in play, and back |

What you make is saved as you go and used in every fight, whichever side has the character (**Custom colours**, Display). Only the
picture changes: match replays and save states are the same with them and without, and online you see your colours while the
other player sees their own. The select screen keeps the game's.

The files are in `palettes/` beside your saves, a text file a character (**Show palettes folder**), with a `[A]` for each button and
under it a line for each of the set's palettes (16 in most games), of 16 colours, `#RRGGBB`, or `-` for the game's own. A set saved as a preset is a file by itself in
`palettes/presets/<Character>/`; put someone else's there to have it on the Preset row.

## View in 3D and Play in 3D

**View in 3D** (Capture, `port/view3d.h`, every game) shows the picture as it is now in the game's own window as flat
cut-outs, each further back and larger by as much, so that from the front it is the game's picture at any spread. The game
waits meanwhile, and it is not there in an online match. The layers are the parts in a fighting game's round (the stage behind,
the two players, shadows and the rest, the stage in front, the panel), or the board's own: the planes of the scenery, the
sprites between them and the fix layer. X or Tab changes between the two; each can be hidden. The controls are listed in the
view, for a gamepad, the keyboard and the mouse; a finger's drag turns it. A photo (RB or F12) is written in `screenshots/` at
twice the window's size, without the list.

**Play in 3D** (its own row, or Start or P in the view) shows each frame the game runs so, from where the camera was left.
Whose each sprite is goes on being learnt from the hit boxes as the game is played. The panel, or the fix layer's writing,
stays flat on the screen, as do the port's readouts, and between a fighting game's rounds the camera goes to the front, so that
menus can be read. It ends with its row, or as an online match begins.

Nothing of either is made or run until it is asked for, and neither changes the game: its state is the same frame by frame. It is
drawn with SDL's GPU API in the window's own frame; with a shader preset or SDL's renderer, on a GPU device of its own and
read back, without the shader. Without the GPU API there is no view.

For checks: `--play-3d` begins it; `--view3d-test PREFIX` writes the last picture's view from the front and turned, counts the
pixels of the front view that are not the game's, and says how long each took; `--view3d-keys KEYS` presses the view's keys in
the window. With `--state-log` and `--picture-log`, runs with and without `--play-3d` must be the same.

## Network stats

In an online match, **Network stats** (the Online page) puts the match's numbers at the bottom, in place of Ping and
Input delay. Simple: the ping and JIT, its jitter (how much the time there and back varies). Detailed adds the last second's
rollbacks (the most frames one went back, and how many) and each player's input delay. Off unless chosen. **Overlay text**
(Display) is the size of all an online match writes over the game: Small, Medium, Large or Extra large.

## Everything else

The smaller things the README leaves out:

- **Start up card** (the launcher's Settings): for a computer that does nothing but play. The launcher opens when you
  sign in, full screen, straight into a game you choose, and the in-game menu's System tab can restart or shut the
  computer down, so a pad or a stick is all it needs. Each game also starts by itself from a command or a frontend:
  [CABINET.md](CABINET.md).
- **Portable mode**: a `portable.txt` beside the launcher keeps every setting, save and replay in a `user` folder
  beside it, for a copy on a drive you carry.
- **Updates**: the launcher says when a newer release is out and updates itself.
- **CRT output on Windows** makes the CRT's mode as the game starts, with Switchres (as GroovyMAME does): CRT Emudriver
  is all it needs, no modes to install. **CRT picture** (the Arcade monitor page, Windows) moves and sizes the picture on
  the CRT with a test grid.
- **Full screen as**: real full screen, or a borderless window over the whole screen.
- **Readouts**: the input lag readout (how many frames a press takes to show, and the port's own time), an FPS
  counter, and the speed readout (the game's own slowdown, and how long this machine takes a frame).
- **Side art**: the game's cover each side of the picture on a wide screen (or split across both, or two covers), as the
  launcher downloaded it or your own, or a blur of the game.
- **Covers or title screens** on the launcher's grid (Filter & Sort > Pictures), and **Title screens** in its Tools tab,
  made from your own ROM sets.
- **Replay slots** (the Capture tab): your own play recorded by hand and played back exactly, from now or from power-on,
  in up to 99 slots, beside the matches that are kept by themselves.
- **Screenshots** with F12, into `screenshots/` beside your saves.
- **Scores and settings** are kept as the board keeps them: an MVS's battery RAM (`eeprom.bin`: the BIOS's settings, the
  games' high scores) and, with System mode on AES, the console's memory card (`memcard.bin`, 2 KB, one for each game).
- **Region** (the Game page): the country the board is set for, Japan, the USA or Europe. A cartridge holds every country's
  version and asks the BIOS which to be: the title, the language, the blood and the usual settings can all change. It is the
  BIOS's one country byte that is changed, so `sp-s2.sp1` (or the AES's) is all it needs; a UniBIOS as `aes.rom` keeps its own.
  Japan's and the USA's MVS boards each keep their own battery RAM (`eeprom-japan.bin`, `eeprom-usa.bin`), so a game begins
  there with that country's settings and scores, and yours are as you left them when you change back.
- **Set up buttons** (the Game page): a picture of an AES control panel lights each button in turn; press the one you
  want for it on your own stick, whatever it is labelled. Online it is in the match's menu too.
- **A + B** and **C + D** on one button each: give them a key or a gamepad button on the launcher's Controllers page.
- **Autofire** per button and **Rapid shot** (the Controls page).
- **Twin stick** (the Controls page; Shock Troopers and Shock Troopers: 2nd Squad): a gamepad's right stick shoots in any of the
  eight ways while the left stick or the d-pad moves, with every weapon, at the game's own fastest rate. A grenade asked for in
  the middle of a burst is thrown as soon as it ends. It is for a soldier on foot: a vehicle's gun fires its own way. Off
  unless chosen; online, each player's own choice. (For another game: `Facts::twinStick`, runtime/runngun.h.)
- **Screen**: the picture turned for a monitor on its side, and the menu and readouts turned with it (Menu orientation).
- **Processor between frames**: the processor kept busy between frames (Full) for the most speed, busy only just
  before each frame (Light) to give back battery life on a Steam Deck, or left to rest (Off).
- **Countdown after the menu**: up to 5 seconds, counted down over the picture, to get your hands back on the stick
  before play resumes.
- **Countdown after rewind** (Training page): Off, 1, 3 or 5 seconds, counted down over the rewound picture after you let
  go of rewind, before play goes on from there.
- **Add to Steam** on Linux (the Steam Deck and Steam Machine): a game's launcher page puts it in Steam's library.
