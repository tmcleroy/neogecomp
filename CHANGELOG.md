# Changelog

## Unreleased

- **Your own clip in Big Picture**: Tools, Saved scenes: Use in Big Picture on a recorded clip plays it there for that game.
  Remove from Big Picture goes back.
- **Windows: a log saved from the launcher is shown in its folder.** Explorer opened Documents instead, and the file, in Downloads, looked lost.
- **Blazing Star had no sound with Slowdown on None** (2x, 4x or 8x): the faster processor didn't wait long enough for the sound
  board to start. It now waits as long as on the real board. Arcade perfect is unchanged.
- **Set up buttons asks whose controller first**: it shows the player and the controller's name before the buttons, and waits
  for a button on it again. A button on another controller chooses that one.
- **Menu button can be Off** (Controllers page): no gamepad button opens the in-game menu, Start and Select together included.
  Esc, F1 and a key or button given to Open the menu still do.
- **Every soundtrack from one folder of discs** (the launcher's Tools tab, Soundtracks from discs): choose the folder your Neo
  Geo CD, PlayStation 2 and Saturn discs are in, see which games are ready and which discs are missing, and extract them all
  in one go ([how](docs/SOUNDTRACK.md)). `CustomSoundtrack.dat` lists the 79 discs for a ROM manager.
- **CRT launcher**: with CRT output on, the launcher opens on the CRT as a 240p list of the games, for a stick and buttons alone.
  Start up's CRT launcher switch turns it off.
- **Cathode shader** (Shader): Jeffrey Wilbur's slot-mask TV from [nativeshvc](https://github.com/jeff-strutb/nativeshvc). Scanlines
  widen as they brighten, colors keep their brightness, and dithered shadows turn see-through.
- **X-99 GP** (`x99gp`), format_c's homebrew racing game (version 0.1): start at any of its three tracks, infinite energy, online
  play and a custom soundtrack.
- **Project Z** (`projectz`), NASPRICH's homebrew horizontal shoot-'em-up (version 1.0): start at any of its seven stages or
  straight at the boss, hit boxes, infinite Z-Bursts, online play and a custom soundtrack.
- **Official releases and homebrew apart**: Filter & Sort in the Library, and the Games page, list every game, only the official
  releases or only the homebrew (Golden Axe Neo Geo, Digger Man, X-99 GP, Project Z). Mods and translations stay with their game.
- **CRT output on Linux** (X11: a CRT on Batocera, say): the game makes its own mode at the board's exact rate as it starts, as on
  Windows, and puts the desktop back at the end. CRT picture works there too. Before, it only took a mode the system listed.
- **Arcade while waiting**: host a match from the launcher and you play the game on your own until someone joins, with the
  match's code at the bottom of the screen. They come into your game as it is and press Start to challenge you; when they
  leave, you play on, still hosting. On unless you switch it off, under Host a match on the Online page.
- **Flashes on another game's stage**: the white, black or red flash of a super move or a heavy blow is there again when you
  fight on a stage from another game, as on the game's own.
- **Metal Slug's Sega Saturn soundtrack**: From a Sega Saturn disc (the game's page, under Sound) makes the arranged music, the
  ending's songs too, from your own disc ([how](docs/SOUNDTRACK.md)).
- **The Neo Geo CD soundtracks of 60 more games**, The King of Fighters '96 to '98, Pulstar, Samurai Shodown, World Heroes and
  Windjammers among them: From a Neo Geo CD (the game's page, under Sound) makes the arranged soundtrack from your own disc
  ([the list](docs/SOUNDTRACK.md)).
- **The Mac download is smaller**: some 5% less for the same games.
- Build: the CMake project can be included as a subdirectory (`NEOGECOMP_ROOT`), and a parent's `SDL3::SDL3` target is
  accepted when it already made one.

## 1.2.0

Twenty-four more games, 180 in all: eight new English translations (The Last Blade 1 and 2, five Samurai Shodowns and Quiz King of
Fighters), fifteen romhacks and bootlegs, and the homebrew Golden Axe. Every fighting game can be fought on the stages of every
other and has a colour editor, every game can be seen and played in 3D, and KOF 2002's training mode shows its frame data
to the end.

- **Larger, clearer text over the game**: training readouts, the FPS line, and an online match's names, score, network stats and chat
  are in new letters at the screen's own size, outlined, with no boxes behind them (High contrast has them). **Overlay font**
  (Display) is Retro, in square dots, or Smooth, the launcher's font; **Overlay text** is Normal, Large or Extra large. An arcade
  monitor keeps the game's own dots.
- **Eight more games: new English translations.** MoriyaMug's of The Last Blade 1 and 2, Samurai Shodown I to IV and V Special, and
  HornheaDD's of Quiz King of Fighters, which was only ever in Japanese. Each has all that its original has: online play, training,
  replays and the rest. Patch your own sets on the authors' pages ([how](README.md#what-you-need)); the originals stay as they are.
- **A patched ROM set is no longer taken for the original.** Some patches keep a file's CRC-32, so the original game ran with the
  patched files. The files' SHA-1 is checked too now, and the message says what is wrong.
- **The Last Blade 2: training's select screen** no longer depends on where in memory the game happens to put it.
- **Frame data no longer stops in KOF 2002's training mode**: after a throw, caught or missed, no more numbers came for the
  rest of the match. Throws have their own numbers now, in KOF '96 to 2002.
- **The training dummy is not knocked out by a long combo**: with Health refills on, life also comes back when half of it is gone in
  the middle of one. In every fighting game; the combo's damage counts on.
- **Frame data for jumps**: how many frames a jump is in the air and, in KOF '96 to 2002, how many it takes to leave the ground
  and to land.
- **Hide spectator count** (Online page): others can watch your match with nothing on your screen saying that one came or
  left. Off at first: the count shows for five seconds as it changes.
- **Your own side art can be a JPG, GIF or BMP**, not only a PNG: `left`, `right` or `split` in the game's side-art folder (Side art >
  Show side art folder), of any size. A picture that is there and not shown now says why: another kind of file, another name,
  or one for Split while it is On. With your own picture shown, nothing is said of a missing cover any more.
- **Side art on Windows with an accent in your user name**: covers, your own pictures and the ones the launcher makes were not
  read or not written.
- **Developer in the launcher's Filter & Sort**: only the games by SNK, ADK, Data East, Visco and so on, or Other for the
  makers of one game. The search finds games by their developer too.
- **Shader settings are the same in every game**: what you change under Display > Shader settings is kept for that shader in
  the whole collection, and no longer has to be set again in each game. Settings you had already made are taken from the
  first game you play with that shader.
- **The in-game menu in your own colours**: a cog beside Resume opens eight themes and every colour of the menu, each set on
  a colour wheel or typed as red, green and blue or hex. **Export theme** writes them to a JSON file, which works in any of
  these ports; to import one, put it in the `menu_themes` folder or drop it on the open menu. All the games share the choice.
- **Colour editor** in every fighting game (Alternative modes), King of the Monsters 1 and 2 and Legend of Success Joe too: point at a colour on the character and slide it, and its
  shades with it, to another. A set for each button, presets, random colours, undo, and files to share. Your colours are used in
  every fight and leave online matches, replays and save states as they were ([how](docs/FEATURES.md#colour-editor)).
- **Android TV**: the app is listed among a TV's apps, with a picture of its own.
- **Twin stick in Shock Troopers and Shock Troopers: 2nd Squad**: a gamepad's right stick shoots the way it is pushed while the
  left one moves. Off unless chosen, on the Controls page. Works online, each player choosing for themselves.
- **View in 3D** and **Play in 3D** (Capture), in every game: the picture as flat cut-outs at their own depths, to turn, pull
  apart and photograph while the game waits, or to play the game in, seen a little from one side with the health bars kept
  flat. Players, enemies and shots are apart where the game's hit boxes are known. Only the picture is changed. Not in online matches ([how](docs/FEATURES.md#view-in-3d-and-play-in-3d)).
- **Stages from other games** in every fighting game: each can be fought on the stages of any other, with their music, from your
  own copies of those games.
- **KOF '98's model viewer** shows the Orochi versions of Yashiro, Shermie and Chris: it had the usual ones under their names.
- **Widescreen in KOF '98 to 2003** no longer has columns of black at the picture's edges.
- **CRT DOS shaders** (Shader): three of Retro Crisis' presets, a sharp computer monitor made for a 4K screen: clean, dirty
  (softer, the colours bleeding) and with scanlines.
- **Network stats take up less room**: Simple is one line at the bottom, the ping and how much it varies (JIT). Detailed adds
  the rollbacks and the input delay. The spectator count shows for a few seconds as someone comes or goes.
- **The King of Fighters '99's Neo Geo CD soundtrack**: From a Neo Geo CD (the game's page, under Sound) makes the arranged
  soundtrack from your own disc, as in the fourteen games that had it. The fights' songs loop without a break.
- **Arranged soundtracks from PlayStation 2 discs** in Garou, The Last Blade 1 and 2, and The King of Fighters '95, '96, '97, 2000
  and 2001: made from your own disc of the NeoGeo Online Collection, on the game's page under Sound. The songs are whole, where the Neo Geo CD cuts them short.
  KOF '95 takes either disc ([how](docs/SOUNDTRACK.md#the-playstation-2-versions-soundtrack-from-your-own-disc)).
- **Region** (Game): play each game as Japan's, the USA's or Europe's, with that country's title, language and rules, on MVS or
  AES. No other BIOS file is needed. Online, the host's choice is used for both.
- **The training dummy's Record and Replay are tested by a machine now**, in every fighting game: a
  recording is made, replayed several times over and from both sides, and has to be the same moves frame by frame. A replay's
  passes also begin on the beat the recording was made on (up to three frames' wait): in Fatal Fury 2 a special move could go
  another way than recorded.
- **A game that only lacks the BIOS says so**: a ROM set with every file but the board's own now asks for `neogeo.zip` beside it,
  in English, Portuguese, Spanish or Korean, where the message named a missing `sp-s2.sp1`.
- **Five more aids in Neo Turf Masters and Neo Turf Masters Plus**, on the Training mode page: Perfect impact, Greens without
  break, Perfect putt power, Putts aimed at the hole and No penalty strokes.
- **Neo Turf Masters Plus starts at its title**, not at the hack's own menu: its cheats are the Training mode page's, and Double
  Yardage is on the Game page. The hack's own menu can still be shown.
- **A + B and C + D on one button each**: two more controls on the launcher's Controllers page, for the rolls, blowback
  attacks and supers that take two buttons at once. Neither has a key or gamepad button until you choose one.
- **Widescreen in the King of Fighters games** shows the right scenery at the picture's edges as the camera moves: a column or
  two there could be of another part of the stage.
- **Ten hacks and bootlegs**, each a game of its own kept with the one it is made from, with that game's features (the fighting
  games' training mode, hit boxes and model viewer among them): Samurai Shodown V (X) and V Perfect, SVC Chaos Plus and
  Super Plus, King of Gladiator (KOF '97), KOF 2000 Plus, KOF 2001 Plus, KOF 2002 Magic Plus II, KOF 2004 Ultra Plus (KOF
  2003), and Neo Turf Masters Plus (TheEnemy's: Scotland as a fifth course, with D on the course screen). Each is played from
  its own set, by FBNeo's name, beside the set of its game.
- **Five hacks more**, kept the same way: Shin Samurai Spirits 2 X (Samurai Shodown II), Windjammers: Endless Breeze (longer
  rounds, more points to win), Pulstar Aegis (armor, autofire), Sengoku 2: Let There Be Blood and Magician Lord: Again
  Changes from Hell.
- **Golden Axe Neo Geo**, h0ffman's homebrew port of Sega's game: widescreen, hit boxes, score attack (one
  credit, its own total score), start at any of its five stages, infinite health and lives, a custom soundtrack, online play.
- **Widescreen in Samurai Shodown V and V Special** reaches the picture's sides in every fight: in some, the scenery stopped
  where the board's picture does.
- **Scene export** takes the picture apart properly: each plane of the scenery and the sprites between them are layers of
  their own, where all the sprites were one. A fight's scene has its parts too: the stage, each fighter, the panel. It is
  the wide picture's in widescreen.
- **Launcher**: Settings and the Library's sorts are in Portuguese, Spanish and Korean too, and Big Picture on Windows no longer
  flashes when it shows a game's live picture.

## 1.0.0

The first release that is not a beta. 109 more games, 156 in all, each with a custom soundtrack, rewind, save states and
online play, and with the training aids that suit its genre. The fighting games gain a model viewer, widescreen reaches every fighting game and eleven
action games more, and every game can show a frame time graph.

- **The sticks can be given to any action**: each way of the right stick, and of the left one, in the launcher's
  Controllers page and in the game's own Set up buttons. The right stick was not heard at all. A way of the left stick
  given to something does that alone, so a stick can be turned a quarter for a screen held upright.
- **A controller's layout set up in the launcher works in the game**: Set up buttons (Controllers) was kept for the
  launcher alone, so the game played the controller as if it had not been set up. The layout keeps the right stick now
  too (one saved before has none: Reset to default, or set it up again). An arcade stick the system knows only as a
  joystick plays as well, as it did in the launcher.
- **Model viewer** in the fighting games: any character by itself, at any size, on a stage or a plain colour, through
  every one of its animations a frame at a time, from a panel on the picture; and saved as pictures, a sheet, an animated PNG
  and a GIF
- A loading screen in place of the game racing by, wherever it is run on to where something begins: Start training, a mode or a
  stage to start at, straight to the title, a jump in a recorded input replay, and the model viewer's characters and stages
- **Character select time** (Game page) in every fighting game whose select screen has a clock: it stands still in training until you
  have chosen, always, or never. Training no longer begins with seconds left on it (Fatal Fury, Double Dragon).
- **Fatal Fury**: in training player 1 can choose any of the three; player 2's cursor makes way
- **Widescreen**: people and things in the stage are drawn right to the sides in the Fatal Fury and Real Bout games, Art of
  Fighting 2, Karnov's Revenge, Samurai Shodown III to V Special, with Invisible walls on too; Ninja Master's no
  longer pushes a fighter back from the sides. Sengoku 2 and Top Hunter have it no more: too much of their stages is
  missing past the sides.
- **Hit boxes**: Fatal Fury Special's face the way the fighter does; Samurai Shodown IV's and Aero Fighters 3's show player 1's
- **Early frame** keeps the frames run-ahead has already made, so it costs about a third less
- **Double Dragon**: Start in Training lets you choose any character for both sides
- **Hit boxes** in Burning Fight, Crossed Swords, Crossed Swords II, Eight Man, King of the Monsters and King of the
  Monsters 2, as the games themselves test them
- **King of the Monsters 2** has the model viewer too: its three monsters, in eight of its cities
- **Mono sound** (Sound): left and right played together, the same in both ears, so that with one earbud in nothing is
  missed. Recordings stay stereo.
- **Frame time**, a gadget every game has (Display > Gadgets > Frame time graph): how long this machine works on each
  frame, as bars against the board's own frame time: green with time to spare, yellow, then red at the line where frames
  begin to drop, so how close a game is to that shows while it still runs at full speed.
- **A red close button in the launcher**, always at its top right: with a gamepad, Right along the tabs gets to it. It was
  there only in full screen, and not in Steam's game mode, so a gamepad alone could not close the launcher.
- **The last 49 of the 109 new games.** Every one has a custom soundtrack, rewind, save states, online play and
  the launcher's pages. What each genre's have in Training mode:
- **Ragnagard** (`ragnagrd`), **Voltage Fighter Gowcaizer** (`gowcaizr`), **Fight Fever** (`fightfev`) and **3 Count Bout**
  (`3countb`), with the full training mode, hit boxes, the frame meter and match replays
- **Legend of Success Joe** (`legendos`), **The Super Spy** (`superspy`), **Eight Man** (`eightman`), **Ninja Combat**
  (`ncombat`), **Crossed Swords** (`crsword`) and **Crossed Swords II** (`crswd2bl`), with a start at any chapter, floor, stage
  or act and endless health
- **Cyber-Lip** (`cyberlip`), **Blue's Journey** (`bjourney`), **Bang Bang Busters** (`b2b`), **Zupapa!** (`zupapa`), **Nightmare
  in the Dark** (`nitd`) and **Digger Man** (`diggerma`), with a start at any stage, hit boxes, invincibility and endless lives
- **Ironclad** (`ironclad`) and **Ninja Commando** (`ncommand`), with a start at any stage, hit boxes and invincibility
- **The Irritating Maze** (`irrmaze`), with its cabinet's own BIOS and its trackball on the stick, a start at any of eight
  mazes, a clock that stands still, endless tries and walls that do not count
- **Magical Drop II** (`magdrop2`), **Panic Bomber** (`panicbom`), **Gururin** (`gururin`), **Treasure of the Caribbean**
  (`totc`), **Ghostlop** (`ghostlop`), **Zintrick** (`zintrckb`) and **Pochi and Nyaa** (`pnyaa`), with a start at any opponent
  or stage and match replays, and **Puzzled** (`joyjoy`), with a start at any floor
- **Football Frenzy** (`fbfrenzy`), **Soccer Brawl** (`socbrawl`), **Neo-Geo Cup '98** (`neocup98`), **Pleasure Goal** (`pgoal`)
  and **Power Spikes II** (`pspikes2`), with match replays, and **League Bowling** (`lbowling`), with a start at any frame
- **Riding Hero** (`ridhero`) and **Thrash Rally** (`trally`), with a start at any race and a clock that stands still, and
  **Stakes Winner** (`stakwin`) and **Stakes Winner 2** (`stakwin2`), with a start at any race and a horse that never tires
- Quizzes: **Quiz Daisousa Sen** (`quizdais`), **Quiz Meitantei Neo & Geo** (`quizdai2`), **Quiz King of Fighters**
  (`quizkof`) and **Chibi Maruko-chan Deluxe Quiz** (`marukodq`), with endless lives and time, and any answer right if you like
- Mahjong and board games: **Mahjong Kyo Retsuden** (`mahretsu`), **Minna-san no Okagesama Desu** (`minasan`),
  **Bakatonosama Mahjong Manyuuki** (`bakatono`), **Janshin Densetsu** (`janshin`), **Idol Mahjong Final Romance 2**
  (`froman2b`) and **Shougi no Tatsujin** (`moshougi`), with a start further in and no hurry to play
- **V-Liner** (`vliner`) and **Jockey Grand Prix** (`jockeygp`), a fruit machine and a horse-racing medal game, with endless
  credits
- **Training mode in Neo Turf Masters and Neo Drift Out**: a start at any hole, holes that never run out and no wind, and a start
  at any stage with a clock that stands still
- **The Ultimate 11** (`ssideki4`) has a custom soundtrack
- **Ninja Combat** and **Ninja Commando** run at the board's speed: their cartridges make the 68000 wait on every read, which they
  did not here
- Custom soundtracks in Blazing Star, Ganryu, KOF 2001, King of the Monsters 2 and Spin Master: a sound effect no longer
  counts as a song
- **Custom soundtracks where the cartridge has no music**: Final Romance 2 and Zintrick play your files where their programs
  ask for songs the cartridge never had
- **Custom music volume** (Sound): how loud a custom soundtrack plays beside the game's effects and voices, from 100% down to
  off, changed as you play and kept for each game. It is on top of any `volume` in `soundtrack.ini`.
- **Double Dragon** (`doubledr`), the fighting game of 1995, with the full training mode, hit boxes, the frame meter, match
  replays, a custom soundtrack and online play with spectating
- **Baseball Stars Professional** (`bstars`) and **2020 Super Baseball** (`2020bb`), with a choice of the team to start
  against, a clock that stands still, an aid that keeps outs from counting, match replays, a custom soundtrack and online play
- **King of the Monsters 2** (`kotm2`), with a start at any stage, endless health and lives, a clock that stands still, score
  attack, a custom soundtrack and online co-op
- **Ganryu** (`ganryu`) and **Spin Master** (`spinmast`), with a training mode that begins at any stage, hit boxes,
  invincibility, infinite health and lives, score attack, a custom soundtrack and online play
- **Savage Reign** (`savagere`) with training mode, match replays, alternative modes, a custom soundtrack and online play
- **Burning Fight** (`burningf`), with a start at any stage, endless health and lives, a clock that stands still, score attack, a
  custom soundtrack and online play
- **Magician Lord** (`maglord`), with a training mode that begins at any stage, hit boxes, invincibility, infinite health and
  lives, score attack, a custom soundtrack and online play
- **Over Top** (`overtop`) and **Top Player's Golf** (`tpgolf`), with a training
  mode that begins at any course or hole, a clock that stands still or holes that never run out, a custom soundtrack, replays,
  rewind and online play
- **Mutation Nation** (`mutnat`) and **King of the Monsters** (`kotm`), with a start at any stage or match, endless health,
  a clock that stands still, score attack, a custom soundtrack and online play
- **NAM-1975** (`nam1975`) and **Neo Bomberman** (`neobombe`), with a training mode that begins at any stage, hit boxes,
  invincibility, infinite lives and bombs, score attack, a custom soundtrack and online play
- **Sengoku** (`sengoku`) and **Robo Army** (`roboarmy`), with a start at any stage, endless health and lives, score attack,
  a custom soundtrack and online co-op
- **Alpha Mission II** (`alpham2`) and **Ghost Pilots** (`gpilots`), with a training mode that begins at any stage, hit
  boxes, invincibility, endless ships, full power, a custom soundtrack and online co-op
- **Puzzle Bobble 2** (`pbobbl2n`), with a start at any round or opponent, no hurry to shoot, a ceiling that stays up, match
  replays, a custom soundtrack and online play with spectating
- **Bang Bead** (`bangbead`), with a start at any opponent, hit boxes, a clock that stands still, match replays, a custom
  soundtrack and online play with spectating
- **Neo Mr. Do!** (`neomrdo`), with a training mode that begins at any round, hit boxes, invincibility, infinite lives, a
  score attack, a custom soundtrack and online co-op
- **Aggressors of Dark Kombat** (`aodk`), **Art of Fighting** (`aof`), **Far East of Eden: Kabuki Klash** (`kabukikl`) and
  **Galaxy Fight: Universal Warriors** (`galaxyfg`), with the full training mode, hit boxes (projectiles too), the frame
  meter, match replays, a custom soundtrack and online play with spectating
- **Puzzle De Pon!** (`puzzledp`), with a start at any of its 39 levels, no hurry to shoot, a clock that stands still, match
  replays, a custom soundtrack and online play with spectating
- **Pop 'n Bounce** (`popbounc`), with a start at any stage, balls to spare, match replays, a custom soundtrack and online
  play with spectating
- **Battle Flip Shot** (`flipshot`), with a start at any opponent, hit boxes, a clock that stands still, match replays, a
  custom soundtrack and online play with spectating
- **Money Puzzle Exchanger** (`miexchng`), with a start at any stage, match replays, a custom soundtrack and online play
  with spectating
- **World Heroes** (`wh1`), **World Heroes 2** (`wh2`), **Art of Fighting 2** (`aof2`) and **Ninja Master's** (`ninjamas`),
  with the full training mode, hit boxes (projectiles too), the frame meter, match replays, a custom soundtrack and online
  play with spectating
- **Sengoku 2** (`sengoku2`), with a start at any stage, endless health and lives, score attack, a custom soundtrack and
  online co-op
- **Top Hunter: Roddy & Cathy** (`tophuntr`), with hit boxes, a start at any stage or straight at its boss, invincibility,
  endless health, lives and time, score attack, a custom soundtrack and online co-op
- **Shock Troopers: 2nd Squad** (`shocktr2`), with hit boxes, a start at any stage, invincibility, endless health, bombs
  and time, score attack, a custom soundtrack and online co-op
- **Prehistoric Isle 2** (`preisle2`) and **Zed Blade** (`zedblade`), with hit boxes, a start at any stage or straight at
  its boss, invincibility, endless ships and bombs, full power, a custom soundtrack and online co-op
- **Baseball Stars 2** (`bstars2`), with a choice of the team to start against, a clock that stands still, an aid that
  keeps your side at bat, match replays, a custom soundtrack and online play with spectating
- **Puzzle Bobble** (`pbobblen`), with a start at any round, no hurry to shoot, a ceiling that stays up, match replays,
  a custom soundtrack and online play with spectating
- **Viewpoint** (`viewpoin`), with the same, endless bombs too; its hit boxes lie on the slanted ground, as the game tests
  them
- **Last Resort** (`lresort`), with hit boxes, a start at any of its five stages or straight at the stage's boss,
  invincibility, endless ships, full power (the unit too), a charge always full, a custom soundtrack and online co-op
- **World Heroes 2 Jet** (`wh2j`), with the full training mode, hit boxes (projectiles too), the frame meter, match
  replays, a custom soundtrack and online play with spectating
- **World Heroes Perfect** (`whp`), with the full training mode (the HERO gauge kept full, if you like), hit boxes
  (projectiles too), the frame meter, match replays, a custom soundtrack and online play with spectating
- **Samurai Shodown** (`samsho`), with the full training mode, hit boxes that follow the zoom, the frame meter, match
  replays, a custom soundtrack (its songs by the character whose stage they play on) and online play with spectating
- **Samurai Shodown III: Blades of Blood** (`samsho3`), with the same; in training you choose both characters, their
  techniques and their levels
- **Samurai Shodown V** (`samsho5`), with the full training mode, hit boxes that follow the zoom, the frame meter, match
  replays, a custom soundtrack (its songs by where they play) and online play with spectating. Its CMC50 (sprites and
  sound program) and NEO-PCM2 (samples) are undone at load from the player's set
- **Samurai Shodown IV: Amakusa's Revenge** (`samsho4`), with the same; in training you choose both characters, their
  techniques and their levels
- **Karnov's Revenge** (`karnovr`), with the full training mode, hit boxes (projectiles and throws too), the frame meter,
  match replays, a custom soundtrack (a stage's song and the faster one as life runs low) and online play with spectating
- **Aero Fighters 2** (`sonicwi2`), with hit boxes, a start at any of its twenty stages or straight at the stage's boss,
  invincibility, endless ships and bombs, full power, a custom soundtrack and online co-op
- **Aero Fighters 3** (`sonicwi3`), with the same: a start at any of its 18 places, in either round
- **Custom soundtracks:** in Andro Dunos, Goal! Goal! Goal!, Last Resort, Viewpoint, Zed Blade and Prehistoric Isle 2 a
  sound effect could be taken for a song and start the wrong file
- **Saves and settings from before are back**: a launcher update in December kept each game's things in a new folder and
  began with an empty one, leaving the old folder unused. The old folder is now moved in, and where the game has been
  played since, the two are joined: nothing is written over, and a file both have is kept in `earlier/`.
- **Windows: scores and settings are kept.** Only a game's first save was ever written; every later one failed, as did
  saving a state over one already in its slot. Saves also work now in a user folder with an accent in its name.
- **The home console's memory card** (System mode: AES): it is always in its slot, so the games that save to one do, and
  offer the save the next time. Each game has its own (`memcard.bin` beside its saves); loading a save state leaves the
  card as it is. What a game's own Option menu sets is still forgotten at power off, as on the console.
- The King of Fighters '99's custom soundtrack: the songs listed as untitled have their titles or the screens they play
  on (Standby, The Survivor, Collapse, Meet Again, Cross Fire and others). Files named `untitled_..` still work.
- Custom soundtrack: a song's file starts again without the silence at its end and beginning, and loop points in MP3
  (`LOOPSTART` tags) and WAV files (a sampler loop) are used, as those in Ogg Vorbis and FLAC files were.

- **Android** (`Neogecomp-android.apk`, Android 9 or later): the launcher and every game in one app for
  64-bit ARM phones and tablets, with a stick and the game's buttons on the screen until a gamepad is used (a thumb
  between two buttons presses both: A+B, C+D). **Add ROM sets…** copies your sets into the
  app: choose `neogeo.zip`, the board's BIOS, with them
- Korean in the launcher and every game's menu; more of both is in Brazilian Portuguese and Spanish.

- Side art has a Show side art folder row: it opens the folder your own left.png, right.png and split.png go in, and
  a picture put there shows at once.

- Frame advance is no longer a row in the menu: P stops the game and O goes on a frame at a time, as before.

- Fatal Fury: King of Fighters with training mode and match replays.

- Fatal Fury 2 with training mode and match replays.

- Fatal Fury Special with training mode and match replays.

- Fatal Fury 3: Road to the Final Victory with training mode and match replays.

- Real Bout Fatal Fury with training mode and match replays.

- Real Bout Fatal Fury Special with training mode and match replays.
- Real Bout Fatal Fury 2: The Newcomers with training mode and match replays.
- Goal! Goal! Goal! with opponent selection, infinite time, hit boxes and match replays.
- **The King of Fighters '94: Team Edit Edition** is now the hack's version 1.4.2, played from FBNeo's `kof94te` set (KOF '95
  style portraits) beside your `kof94` set: choose the `kof94te` zip, 7z or folder in the launcher. It took only the IPS
  patches of version 1.2.4 before, so FBNeo's set was turned down; those patches are no longer used. Save states and
  replays made with 1.2.4 do not load in it. It also runs with the cartridge's own wait states now, as KOF '94
  does, which 1.2.4 could not
- **Timing:** the waits of a cartridge's second program ROM (200000-2FFFFF) are counted for the code run from it, not only
  for what is read there: KOF '94: Team Edit Edition, whose own code is there, keeps step with the MiSTer core
- **Metal Slug 5**: its text is shown again: the score, arms, bombs, time and credits
- **Widescreen** in Burning Fight, Mutation Nation, Sengoku, Sengoku 3, King of the Monsters, King of
  the Monsters 2, Magician Lord, Ninja Combat, Blue's Journey and Cyber-Lip: the scenery goes on past the old edges, from the games' own maps. Places drawn for one screen only stay 4:3
- **Widescreen in every fighting game**: Ragnagard, Voltage Fighter Gowcaizer, 3 Count Bout and Fight Fever have it too (the
  picture only: their fighters keep the original walls). Fixed: The Last Blade's stages fill the wide picture, and there are no more
  black bands or wrong tiles at the sides of stages in Kizuna Encounter, KOF '95, KOF 2002, Fatal Fury 3 and Matrimelee

## 0.4.0-beta.1

Fifteen more games, forty-seven in all: Breakers, Rage of the Dragons, SNK vs. Capcom: SVC Chaos and The King of
Fighters '94: Team Edit Edition with the full training mode, Metal Slug X, 3, 4 and 5, Pulstar and Andro Dunos, Super
Dodge Ball, and Super Sidekicks 1, 2, 3 and The Ultimate 11. Display > Overscan now crops the Neo Geo's 8-pixel CRT
side margins (304 x 224) by default, and the launcher adds Sort by Date added.

- **Overscan** (Display page): crops the Neo Geo's 8-pixel left and right CRT overscan margins by default (`304 x 224`,
  as on an arcade monitor, MAME and MiSTer), removing the black bars between side art and the picture in games like
  Metal Slug and Andro Dunos, fixing Metal Slug 5's flickering edge columns, and giving every game its true 4:3 shape;
  switch to **Full (320x224)** to show the outer margins (and Arcade monitor CRT output always sends the full signal)
- **Breakers** (`breakers`), with the full training mode, hit boxes (projectiles too), the frame meter, replays, a
  custom soundtrack (its 23 songs) and online play with spectating
- **Rage of the Dragons** (`rotd`), with the full training mode (you choose both fighters of both pairs), hit boxes
  (projectiles and the partner's too), the frame meter, replays, a custom soundtrack (its songs by name) and online play
  with spectating. Its CMC50 (sprites and sound program) and NEO-PCM2 (samples) are undone at load from the player's set
- **SNK vs. Capcom: SVC Chaos** (`svc`), with the full training mode, hit boxes (projectiles and throws too), the frame
  meter, replays, a custom soundtrack (its 32 songs) and online play with spectating. Its NEO-PVC (program), CMC50
  (sprites and sound program) and NEO-PCM2 (samples) are undone at load from the player's set
- **The King of Fighters '94: Team Edit Edition** (`kof94te`), Matt Greer's hack of KOF '94 that adds custom teams, kept with KOF '94 in
  the launcher, with the full training mode, hit boxes, replays and online play. You bring the hack's IPS patch files
  (version 1.2.4, in a `kof94te` folder or zip beside your `kof94` set): they are applied as the set loads, and nothing of
  the hack is shipped
- **Pulstar** (`pulstar`), with the shoot-'em-up feature set: Start at stage (all nine, with Begin at the stage) and
  Straight to the boss, Hit boxes (the ship, enemy bullets, enemies and player shots), Cheats (invincibility, infinite
  ships and Full charge, the cannon's gauge filled), a custom soundtrack (its 18 songs) and online co-op
- **Sort by Date added** in the launcher (Library > Filter & Sort, and the sidebar's Sort): the newest games first.
  The launcher also takes recomp-common's latest (Big Picture shows the chosen game playing).
- **Metal Slug 5** (`mslug5`), with the same features as Metal Slug 4: start at mission, its checkpoints or boss, hit
  boxes, the cheats, call the Slug with D, score attack, online co-op, and a custom soundtrack that also replaces the
  missions' recorded music. Its NEO-PVC (program), CMC50 (sprites and sound program) and NEO-PCM2 (samples) are undone
  at load from the player's set
- **Metal Slug 4** (`mslug4`), with start at mission and start in the mission at its checkpoints or boss (parts of
  the mission, set up as the game sets them up), hit boxes (every test the game makes, the pickups too), the cheats
  (invincibility, first weapon, infinite ammo, grenades and cannon shells, the vehicle's armour, lives and time, call
  the Slug with D), score attack, a custom soundtrack and online co-op. Its cartridge's CMC50 (sprites and sound
  program) and NEO-PCM2 (samples) are undone at load from the player's set
- **Metal Slug 3** (`mslug3`), with start at mission and start in the mission at its checkpoints or boss (each a part
  of the mission, set up as the game sets it up), hit boxes (every test the game makes, the pickups too), the cheats
  (invincibility, first weapon, infinite ammo, grenades and cannon shells, the vehicle's armour, lives and time, call
  the Slug with D), score attack, a custom soundtrack and online co-op. Its cartridge's SMA chip (program order and
  banks) and sprite encryption are handled at load from the player's set
- **Andro Dunos** (`androdun`), with the shoot-'em-up feature set: Start at stage (all seven, with Begin at the stage) and
  Straight to the boss, Hit boxes (ships, enemy bullets, enemies, ground, player shots, items), Cheats (invincibility,
  infinite ships, max power), a custom soundtrack and online co-op
- **Super Dodge Ball** (`sdodgeb`, Kunio no Nekketsu Toukyuu Densetsu), with the arcade sports features: Start at court
  (seven courts, with Begin at the stage), infinite time, life and POW always full, hit boxes (where the game measures
  each fighter from, and the ball's reach on the floor), scoring readouts (each team's life, the POW gauges and the
  clock), match replays (Coin takes over either team, the computer's too), a custom soundtrack (15 songs) and online play
- **The Ultimate 11** (`ssideki4`, Super Sidekicks 4), with the sports features: match replays and online sets (the
  whole match one file), hit boxes (the ball and the players the game has on the picture)
- **Super Sidekicks 3: The Next Glory** (`ssideki3`), with the sports features: match replays and online sets (the whole
  match one file), hit boxes (the ball and the players the game has on the picture)
- **Super Sidekicks 2** (`ssideki2`, The World Championship), with the sports features: match replays and online sets
  (the whole match one file), infinite time, hit boxes (the ball and every player, where the game has them on the picture)
- **Super Sidekicks** (`ssideki`), the first of its series in the launcher's Library, with start against a team (and
  Begin at the stage), match replays and online sets, infinite time, hit boxes (every player and the ball, and each reach
  the game tests for a tackle, a shot or a save). Its cartridge's PRO-CT0 security chip is answered as the board's does,
  so the game's own program runs unchanged
- **Metal Slug X** (`mslugx`), with start at mission and start in the mission at its checkpoints or boss, hit boxes
  (every test the game makes), the cheats (invincibility, first weapon, infinite ammo, grenades and cannon shells, the
  Slug's armour, lives and time, call the Slug with D), score attack, a custom soundtrack and online co-op. Its
  cartridge's protection chip is answered as the board's does, so the game's own program runs unchanged

## 0.3.0-beta.1

Seven more games, thirty-two in all: The King of Fighters '99, 2000, 2001 and 2003 and The Last Blade with the full
training mode, Metal Slug 2 and Blazing Star with their practice tools. Your own cheat files, a preferred side online,
shader settings while playing, a countdown after rewind, and fixes for One frame less, Slowdown and the custom
soundtrack. Online play's protocol changes: both players need this version.

- **Countdown after rewind** (Training page): Off, 1, 3 or 5 seconds counted down over the rewound picture after you let
  go of rewind, so you can get your hands back on the controls before the game goes on
- **The launcher's window shows at once**, with **Loading games…** while the games' programs answer (on Windows, where
  Defender scans each program the first time it runs, the window could take half a minute to show)
- **No launcher flicker on variable refresh (VRR) screens**: the launcher draws at the screen's rate while it is the front
  window, instead of dropping to 4 frames a second whenever the mouse was still
- **Preferred side online**: the Online page's **Preferred side** (No preference, Player 1, Player 2) picks the side you
  play, hosting or joining. A player with a preference gets it; both wanting the same side, it is picked at random and
  the chat says so; neither, the host is player 1 as before. Online play's protocol changes with it: both players need
  this version
- **One frame less** no longer garbles sprites in games still writing them after vertical blank begins (Blazing Star's
  charged shot flashed as white shapes; Metal Slug 2 as it slows down): the picture is now the board's own next one,
  pixel for pixel. It takes about twice the processor time a frame, and only for frames that are shown
- **Smoother after a state is put back** (rewind, run-ahead, online rollback, One frame less): the 68000's last bus times
  are no longer carried over, which could make a frame's drawing take 30-60 ms
- **Blazing Star** (`blazstar`), with the shoot-'em-up feature set: Start at stage (all seven, with Begin at the stage) and
  Straight to the boss, Hit boxes (ships, enemy bullets, enemies, player shots, items), Cheats (invincibility, infinite
  ships, max power and Full charge, the shot charged at once), a custom soundtrack and online co-op
- **Shader settings while playing**: Display > Shader settings lists the shader's own settings (scanline strength, mask,
  curve, brightness and the rest, as its maker named them) and changes the picture as you step them. Each shader keeps
  its own, and Default puts a row back to the shader's value
- **Metal Slug 2** (`mslug2`), with start at mission and start in the mission at its checkpoints or boss, hit boxes
  (every test the game makes), the cheats (invincibility, first weapon, infinite ammo, grenades and cannon shells, the
  Slug's armour, lives and time, call the Slug with D), score attack, a custom soundtrack and online co-op
- **Slowdown: None (8x, 96 MHz)**: the 68000 at eight times the board's speed, for the few late frames 4x still leaves
  in Metal Slug's heaviest scenes
- **Quit to launcher, one key or button**: the launcher's Controllers page has a new row for it, empty until you give it
  one. Pressed, the game quits at once and the launcher is back, as the menu's Quit game does
- **The King of Fighters 2003's training select**: Start training reached the team select with 5 of its 16 seconds
  left, so the clock ran out while player 2's team was being picked and the game picked the rest at once. It now hands
  the select over as the cursors appear, with the clock almost full
- **The training dummy keeps jumping or crouching after the menu**: opening the menu with Start and Select could reach
  the game as one tap of Select (Replay), and with nothing recorded the dummy stood still until its row was chosen again.
  The menu's Select is no longer a tap, and a tap with nothing recorded leaves the dummy as it was
- **The King of Fighters 2000** (`kof2000`), with the full training mode, match replays, a custom soundtrack and online
  play: player 1 picks both teams of four and their order (the last of each team its striker), hit boxes, frame data, the
  gauge kept full (Counter and Armor modes still run out) and the strikers' stocks kept
- **The King of Fighters '99** (`kof99`), with the full training mode, match replays, a custom soundtrack and online
  play: player 1 picks both teams of four and their order (the last of each team its striker), hit boxes, frame data, the
  gauge kept full (Counter and Armor modes still run out) and the strike bombs kept
- **The mouse pointer hides while it is still**: two seconds after it last moved, in the game; it comes back as soon as
  the mouse moves, and stays while the menu, the button setup or the CRT picture adjustment is open
- **Start training works with the System mode on AES**: it ran unseen for three minutes and fell back to the attract mode
  (a home console's game stops at its own mode select). A training session now runs on the arcade board, as online play
  does, and Start in: Training works in AES mode too; Reset goes back to the home console
- **Slowdown off no longer locks games on "This ROM cartridge is for use with original SNK boards only"**: ten games
  (KOF '96, '97 and '98, Garou, both Last Blades, Art of Fighting 3, Kizuna Encounter, Samurai Shodown V Special and
  Matrimelee) check for a copied board the first time they start, and with Slowdown on None that check failed and the
  warning came back at every start. A game already locked on it starts again by itself, its scores and settings kept
- **Slowdown: None (2x) is now 2x**; it ran at 4x, as None (4x) does
- **Your own cheats**: the games read FinalBurn Neo's and MAME's cheat files (and Nebula's), put in a `cheats` folder, and
  list them on the in-game menu's Cheats tab, each off until you switch it on ([how](docs/CHEATS.md), #47)
- **The Last Blade** (`lastblad`), with the full training mode, match replays, a custom soundtrack and online play: player 1
  picks both characters and their Power or Speed, hit boxes on the fighters at every zoom, frame data, the power gauge
  kept full, and Coin taking over the computer's side of a replay
- **The King of Fighters 2001** (`kof2001`), with the full training mode, match replays, a custom soundtrack and online
  play: player 1 picks both teams of four, their order and their strikers, and every power stock the strikers allow is kept
- **The King of Fighters 2003** (`kof2003`, the NEO-PVC cartridge), with the full training mode, match replays, a custom
  soundtrack and online play: player 1 picks both teams, their leaders and their order, hit boxes as the game's own
  drawing of them has them (throws' and projectiles' too), frame data, every power stock kept, and Coin taking over the
  computer's side of a replay
- **Custom soundtrack**: `songs.txt` lists the songs by title in every game (a file can be named `esaka.flac` as well as
  `21.flac`). A few pieces no title could be settled for are listed as untitled, with their length
- Fixed: a custom song went silent a second or so into a round in the games with SNK's sound driver, where the board's
  music plays on
- Fixed: KOF 2000's custom soundtrack took some of its sounds for music and missed its songs
- Fixed: with a custom soundtrack on, a fighter's voice or a sound effect could be taken for a piece of music and start,
  restart or stop a song (the games with SNK's sound driver)
- Fixed: Samurai Shodown V Special's custom win song stayed at its first moment for 3 seconds (the game asks for it on
  every frame)

### Fixed

- **A black window with a shader on, once the picture or the menu grew past a size**, on PCs whose graphics driver
  forces antialiasing (an override in the NVIDIA control panel): the picture is now drawn to the window, never copied,
  which such a window refuses at any size but its own.

## 0.2.0-beta.1

Fourteen more games, twenty-five in all: three more King of Fighters, Samurai Shodown V Special, Art of Fighting 3 and
Kizuna Encounter with the full training mode, and the first run-and-guns, shooters, beat-'em-up, puzzle game and arcade
sports, each kind with practice tools of its own. Online play in all of them (both players need this version).

- **The King of Fighters '94** (`kof94`), with the full training mode, match replays, a custom soundtrack and online play.
  Its cartridge makes the 68000 wait a cycle on every word it reads from it, which the board now does (`rom_wait`), so
  the game runs at the arcade's speed, slowdown included
- **The King of Fighters '95** (`kof95`), with the full training mode, match replays, a custom soundtrack and online play
- **The King of Fighters '96** (`kof96`), with the full training mode, match replays, a custom soundtrack and online play
- **Samurai Shodown V Special** (`samsh5sp`, CMC50 cartridge), with the full training mode, match replays and online play: hit boxes on the fighters at every zoom, frame data, the rage gauge held full, the clock held, and Coin taking over the computer's side
- **Art of Fighting 3: The Path of the Warrior** (`aof3`), with the full training mode, match replays and online play: hit boxes (throws' and projectiles' too) on the fighters at every zoom, frame data, life and spirit refilled, the clock held, and Coin taking over the computer's side
- **Kizuna Encounter: Super Tag Battle** (`kizuna`), with the full training mode, match replays, a custom soundtrack and
  online play: player 1 picks both teams and who begins, hit boxes on the fighters at every zoom, the waiting partner's
  life refilled too, and Coin taking over the computer's side of a replay
- **Metal Slug** (`mslug`), with the run-and-gun feature set: Start at stage (all six missions, with Begin at the stage), Start in the stage at (three checkpoints in every mission, or its boss), First weapon, Infinite ammo, Call the Slug (D brings one in), Hit boxes (soldiers and the Slug, enemies, breakable scenery, every attack as the game tests it, touch boxes, where items and the Slug are got, and trigger zones), Cheats (invincibility, infinite Slug armour, lives, grenades and time), Score attack, custom soundtrack and online co-op
- **Shock Troopers** (`shocktro`) and the run-and-gun feature set (`runtime/runngun.h`): Start at stage (all 16 stages across Jungle, Mountain, Valley and Final Stage, with Begin at the stage), Hit boxes (player, enemies, enemy bullets and player shots, with customisable colours), Cheats (invincibility, infinite health, infinite lives, infinite bombs, infinite time) and Score attack (one credit, no continues, no cheats, saved best score)
- **Strikers 1945 Plus** (`s1945p`, CMC42 cartridge) and the shoot-'em-up feature set (`runtime/shmup.h`): Hit boxes (ship, enemy bullets, enemies, player shots and ground enemies, with customisable colours), Start at stage (and Begin at the stage) with Straight to the boss, and Cheats (invincibility, infinite ships, infinite bombs, max power)
- **Sengoku 3** (`sengoku3`, CMC42 cartridge) and the beat-'em-up feature set (`runtime/beat.h`): Start at stage (and Begin at the stage), Cheats (infinite health, infinite lives, infinite time) and Score attack (one credit, no continues, no cheats, saved best score)
- **Twinkle Star Sprites** (`twinspri`), a shooter played against an opponent on the other half of the screen: online
  play, match replays (Coin takes over either side, the computer's too) and a custom soundtrack. The Training mode page
  has Start at opponent (all eleven, with Begin at the stage), Endless round, Endless bombs, Full charge, Opponent stands
  still and Hit boxes (players, shots, enemies and attacks, chain explosions, items).
- **Magical Drop III** (`magdrop3`), the first puzzle game: online play, match replays of Challenge Mode and two-player
  matches (Coin takes over either side, the computer's too) and a custom soundtrack. The Training mode page has Start at
  opponent (Challenge Mode), Endless quota and Lines wait (no line drops by itself on your side). Survival Mode and
  Magical Journey play as on the board.
- **Windjammers** (`wjammers`) and the arcade sports feature set (`runtime/sports.h`): Start at court (Beach, Lawn, Tiled, Concrete, Clay, Stadium, with Begin at the stage), Match replays (Keep my matches, frame-by-frame playback and takeover) with online first-to set tracking, Practice aids (infinite time, endless set) and Hit boxes (player 1, player 2 and disc, with customisable colours)
- **Street Hoop** (`strhoop`, also Street Slam and Dunk Dream), with the arcade sports features: Start at court (Beach,
  Park, Back alley, Hall, Arena, with Begin at the stage), infinite time, super shots always ready, hit boxes (both teams,
  the ball and the hands that catch it), match replays (Coin takes over either team, the computer's too) and online play.
- **KOF '95, '96, '97 and 2002, training mode on the home console (AES)**: in Single play and Single VS, player 1's
  controls now choose player 2's fighter too, as they do for teams
- **Hit boxes one over another** all show (a large one hid those under it), and those as large as a soldier or a blast are see-through; exporting a scene with a shooting game's hit boxes on no longer stops the program
- **Side art, with the games' covers**: a Side art page under Display fills the sides of a wide window
  (recomp-common #189). **Cover** shows the cover the launcher shows for the game on both sides of the picture, and **Two
  covers** its next cover on the right. The covers are the ones the launcher downloads (Tools > Covers), or your own; a
  game downloads nothing itself. **Blurred game** fills the sides with a blur of the game instead.
- **Launcher: messages from the developer**: news about the port (online play being down, say) in a strip like the new
  version's, with Dismiss until the launcher is next opened, or for good with "Do not show again". Read from GitHub when
  the launcher opens, with the update check, and switched off with it.
- **The training dummy's recordings**, in every fighting game: a recording is exactly what was pressed (with run-ahead or
  the input lag readout on, a few frames of Right were written into it every few seconds, which broke its moves); Start
  over, rewind, a loaded state and Start training again no longer lose the recordings, and a recording with nothing
  pressed in it leaves the slot's as it was; Coin works them in AES mode (Select); and the note after a recording says
  what plays it (Coin once, not twice)
- **Set up buttons during an online match**: the match's own menu (Esc) has it now, on its Match tab. It changes only
  your own buttons, at once; the game stands still for both players while the menu is open, as before.
- **Online: invitations**: an invitation says its match's set (Casual, FT3, FT5 or FT10); when two players invite each
  other at about the same time, the second one's game joins the first one's match instead of both waiting.
- **Online: spectators shown to the players**: both players see "N SPECTATORS" at the top right (the host's count
  travels with its controls; online protocol 8).
- **Online: every waiting room player's ping**: each player in the waiting room shows "Ping ~38 ms" beside their flag, the
  same guess as for a hosted match, so you can pick whom to invite.

## 0.1.0-beta.1

The first beta: eleven Neo Geo MVS games, each one's own 68000 and Z80 code translated ahead of time into C++ and run
on a Neo Geo board written for this project, checked frame by frame against the MiSTer NeoGeo core. Online play with
rollback in every game, and a full training mode and match replays in every fighting game.

- **The games**: The King of Fighters '97, '98 and 2002, The Last Blade 2, Garou: Mark of the Wolves, Waku Waku 7, Breakers Revenge, Power Instinct Matrimelee, Samurai Shodown II, Neo Turf Masters and Neo Drift Out: New Technology
- **Arcade accurate by default**: the board's speed and timing, checked against the MiSTer core's simulation (docs/ACCURACY.md)
- **Online play**: rollback netcode, a lobby and invitations, spectators, first-to sets with rematches, chat, and the router's port opened for you, with a relay as the last resort
- **The match's menu online**: Esc or a gamepad's menu button, as in CPS-2 Recomp: the game stands still for both while either player is in it; training for both with the host's options (hit boxes, frame data, refills) on both screens, rematch, reset game
- **Training mode** in every fighting game: hit boxes, frame data, a frame meter, input history, combo damage, refills, and a dummy that guards, records, replays and answers; Start in Training goes straight to a session
- **Match replays**: every match kept, to watch with the training displays on, frame by frame, and to take over from any moment
- **Video**: record video, save the last minute as a replay video, and export a kept match to MP4
- **Save states, rewind, run-ahead, fast forward** and the practice point
- **The launcher**: your ROM folder checked set by set, covers and title screens, controller set-up with an AES pad's layout, shaders and CRT output, Add to Steam, and updates from the releases
- **The in-game menu**: the same tabbed menu as the other ports, Set up buttons on a picture of the control panel
- **Sound**: the YM2610 at full rate, filtered down, with a choice of softer sound

## Development before 0.1.0-beta.1

- Neo Turf Masters and Neo Drift Out: New Technology, the first games that are not fighting games: free play, online play, rewind, run-ahead and save states, with no training mode yet
- Samurai Shodown II, with the training mode: hit boxes on the fighters at every zoom, the POW gauge kept full as the game's rage, the clock held at 99 (the game shows it as 98: any higher and it holds the fighters still), and Coin taking over the computer's side in a replay
- Title screens (the Tools tab) are made with free play on, as meant: they were made with it off and showed INSERT COIN. Delete a game's title.png in its saves folder to have it made again
- The Library's Pictures start as Cover (until you choose otherwise, Last screen included), and Title screen is a choice: the Tools tab's Title screens makes each game's title (the logo, no input) from your ROM sets, two games at a time, passing over any made already
- The Last Blade 2's hit boxes stay on the fighters as the camera zooms out: they were zoomed about the wrong point
  and a little too far, up to 12 pixels off across and 16 down at the widest. Waku Waku 7's too: they slid up to 9
  pixels across at the middle zooms
- Set up buttons in the in-game menu (Game tab), as the CPS-2 ports have it, on a picture of an AES control panel: the
  stick, then A B C D in one row, Coin and Start. Press the button you want for each as it lights up (a keyboard or a
  gamepad, either player), try them, Start keeps them; kept in settings.ini as the launcher's Controllers page keeps them
- Keep my matches keeps each match as a file of its own: two matches went into one replay when the next began within
  15 seconds (1P on to the next opponent, a continue, a rematch). A match now ends where the game ends it: the loser's
  continue or game over, a second player coming in, or the next match's first round (all eight games)
- the replay viewer's controls, one job to a button: A, B and C switch the hit boxes, the input display and the frame data
  (D no longer cycles through them); D held with Left or Right goes to the round before or the next, with Up marks the
  loop, with Down goes back to the very beginning. Down, Up, Left and Right are as before. The bar's legend says each
- Coin while watching a replay takes over player 2 again (Start player 1): in a one-player match player 2 is the computer's,
  which read no controls, so Coin did nothing; now it is yours (KOF '97, KOF '98, Garou, The Last Blade 2, Waku Waku 7, Breakers Revenge and Matrimelee)
- Save scene and Record clip write the whole scene now (the picture, the sprites and the fix layer, a layer folder per
  frame for a clip): they wrote an empty scene.json, and the launcher's Tools tab had no Saved scenes card or Scene
  diorama without the diorama page, which now ships with the games
- the first build: KOF '97, The Last Blade 2, Garou, Waku Waku 7, Breakers Revenge
- The King of Fighters '98 (MAME's kof98, the MVS cartridge): its program decrypted at load and its cartridge's
  protection chip (the overlay at 000100 the game checks before a match), with the training mode, replays and online
  play as the others
- Power Instinct Matrimelee, with the training mode (its CMC50, NEO-PCM2 and program order undone as the set loads)
- The King of Fighters 2002 (MAME's kof2002), with the training mode, replays (Coin takes over the computer's side too)
  and online play as the others (its CMC50, NEO-PCM2 and program order undone as the set loads, as Matrimelee's)
- training mode in all five games: training session, Dummy page (Record, Replay, guard, answers), frame data and
  frame meter, hit boxes as each game tests them, input history, combo damage
- straight into training: Start in Training (launcher or menu) or the Training page's Start training opens the game
  at a training session's select screen; the session is the board's own state (no toggle): a Reset ends it
- the training aids (refills, clock, readouts, hit boxes, the dummy) work only in a session
- select screens in training: player 1's controls pick player 1's side, then player 2's (not both at once)
- the Dummy page as cps2recomp's, with what the dummy does as one choice, "Dummy does" (Own controls, Stands, Crouches,
  Jumps, Record, Replay, Replay any slot; a settings file with the old switches is read into it), recording slot, when a
  recording starts and where a replay starts, answers now and then
- the Training page: Start training is its first row, the input history and the input display sit together, and the
  Speed row is left to the Game page
- the frame meter and the frame data drawn as in cps2recomp: the same cells, colours, dark box and place, the advantage
  and the last move's startup, active and recovery beside each fighter for five seconds
- the frame meter stands still once both fighters are free, and starts afresh with the next move
- hit boxes follow the zoom in Waku Waku 7 and The Last Blade 2
- Waku Waku 7's training tools in two-player rounds (the clock held, the dummy, the readouts): its round was not seen
- run-ahead, rewind and online rollback keep the sound exactly (the sound filter's last samples are in the saved state)
- cleaner sound: the YM2610 at full rate and filtered down (no more hiss), no more crackle from a short sound queue
- sound as the MiSTer core's YM2610: the SSG's volume curve (quiet notes were a third as loud) and ADPCM-A's steps
- accuracy against the MiSTer core simulated cycle by cycle: KOF '97's cartridge wait state, the watchdog as the board's
  chip has it, the auto-animation counter (KOF '97's random numbers read it), sprites taller than 32 tiles
- the 68000's interrupts, the reset's release, the Z80's start and the YM2610's timers as the MiSTer core has them:
  KOF '97's fight now plays as the core's (it drifted apart at frame ~2250 before)
- the 68000's code translated, exactly as the interpreter runs it
- rewind shows each moment as it goes back (the picture stayed put while only the hit boxes moved)
- KOF '97's and Last Blade 2's covers download (their names were not the libretro thumbnails')
- a new icon: the Neo Geo pad's four buttons
- Start: Straight to the title works (each game's title frame was missing): the BIOS's memory check (the green screen,
  as the board shows it) and the NEO-GEO logo run unseen; The whole boot shows them
- match replays: every match kept by itself, offline or online (both sides keep an online one); the menu's Replays tab
  (Keep my matches, the Replay viewer page, the saved matches, as in cps2recomp) and the launcher's Tools tab play them in
  a viewer (stop, step, rewind, slow, round jumps, loop, take over a side, mouse bar), with the hit boxes, input display,
  input history, frame data, frame meter and combo readout each switched on for replays by itself; the replays recorded by
  hand are the Capture tab's Replay slots page
- no Gadgets page and no Side art options or Make side art tool: no game here had anything to show in them (the Speed
  readout is on the Display page)
- online play
- watching a running match from the lobby (Watch), or by code, with Allow spectators for hosts
- launcher: a game's pane says what is that game's only (THIS GAME ONLY box), Settings says it is for every game
- full screen is one setting for every game in the collection: on for one, every game starts full screen
