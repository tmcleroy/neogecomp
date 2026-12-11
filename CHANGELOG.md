# Changelog

## Unreleased

- **Windjammers** (`wjammers`) and the arcade sports feature set (`runtime/sports.h`): Start at court (Beach, Lawn, Tiled, Concrete, Clay, Stadium, with Begin at the stage), Match replays (Keep my matches, frame-by-frame playback and takeover) with online first-to set tracking, Practice aids (infinite time, endless set) and Hit boxes (player 1, player 2 and disc, with customisable colours)
- **Online: invitations**: an invitation says its match's set (Casual, FT3, FT5 or FT10); when two players invite each
  other at about the same time, the second one's game joins the first one's match instead of both waiting.
- **Online: spectators shown to the players**: both players see "N SPECTATORS" at the top right (the host's count
  travels with its controls; online protocol 8).
- **Online: every waiting room player's ping**: each player in the waiting room shows "Ping ~38 ms" beside their flag, the
  same guess as for a hosted match, so you can pick whom to invite.
- **Shock Troopers** (`shocktro`) and the run-and-gun feature set (`runtime/runngun.h`): Start at stage (all 16 stages across Jungle, Mountain, Valley and Final Stage, with Begin at the stage), Hit boxes (player, enemies, enemy bullets and player shots, with customisable colours), Cheats (invincibility, infinite health, infinite lives, infinite bombs, infinite time) and Score attack (one credit, no continues, no cheats, saved best score)
- **Strikers 1945 Plus** (`s1945p`, CMC42 cartridge) and the shoot-'em-up feature set (`runtime/shmup.h`): Hit boxes (ship, enemy bullets, enemies, player shots and ground enemies, with customisable colours), Start at stage (and Begin at the stage) with Straight to the boss, and Cheats (invincibility, infinite ships, infinite bombs, max power)
- **Sengoku 3** (`sengoku3`, CMC42 cartridge) and the beat-'em-up feature set (`runtime/beat.h`): Start at stage (and Begin at the stage), Cheats (infinite health, infinite lives, infinite time) and Score attack (one credit, no continues, no cheats, saved best score)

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
