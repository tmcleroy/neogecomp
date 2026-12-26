# A custom soundtrack

Each game can play your own music files in place of the board's music: an arranged soundtrack, say. The sound
effects and voices stay the board's.

1. Switch on **Custom soundtrack** (the in-game menu's Sound tab; it is on in Enhanced, off in Pure).
2. On a game's page, under Sound, **Choose…** the folder your music files are in (`.ogg`, `.flac`, `.mp3` or
   `.wav`). With none chosen, the game uses the `soundtrack` folder in its own settings folder
   (`~/Library/Application Support/<Game>/` on macOS, `~/.local/share/<Game>/` on Linux and Steam Deck,
   `%APPDATA%\<Game>\` on Windows, `user/<Game>/` beside the launcher in portable mode), which it makes.

That is all it takes: **a folder of music plays as a playlist**, in place of all the game's music, one file after
another in their names' order (`2 ...` before `10 ...`), and from the first again after the last. Choose **On,
shuffled** for a random order.

If your music drowns out the voices and effects, turn down **Custom music volume** on the same Sound tab: it changes only
your own music, at once, and each game keeps its own.

**To replace particular songs** instead, name each file after the hexadecimal song number it replaces (`21.flac`,
`2A.ogg`, `30.mp3`). The game writes the list of every music song it finds as `songs.txt` into the folder whenever it
starts with the soundtrack on, with the songs' titles (every game but The Last Blade and KOF 2003): there a file can go by the
song's short name instead (`esaka.flac`). The titles are VGMRips' (SVC Chaos's are its soundtrack CD's, Rage of the Dragons' its CD's and VGMRips', and those of Samurai Shodown, III, IV and V, Karnov's Revenge, World Heroes 2 Jet, World Heroes Perfect, Aero Fighters 2 and 3, Last Resort, Viewpoint, Prehistoric Isle 2, Zed Blade, Shock Troopers: 2nd Squad, Baseball Stars 2, Puzzle Bobble, World Heroes, World Heroes 2, Art of Fighting 2, Ninja Master's, Sengoku 2, Top Hunter, Aggressors of Dark Kombat, Art of Fighting, Kabuki Klash, Galaxy Fight, Puzzle De Pon!, Pop 'n Bounce, Battle Flip Shot, Money Puzzle Exchanger, Puzzle Bobble 2, Bang Bead, Neo Mr. Do!, Sengoku, Robo Army, Alpha Mission II, Ghost Pilots, Mutation Nation, King of the Monsters, NAM-1975, Neo Bomberman, Savage Reign, Burning Fight, Magician Lord, Over Top, Top Player's Golf, Double Dragon, Baseball Stars Professional, 2020 Super Baseball, King of the Monsters 2, Ganryu, Spin Master and every game added after them are the screens and stages they play on), matched to the numbers by each song's length and by
the screens it plays on; a few pieces are listed as untitled, with their length. Two cartridges have no music of their own
(Idol Mahjong Final Romance 2 and Zintrick): their programs still ask for songs, and your files answer. Once one file is named for a song, the
folder works this way: a song you have no file for plays as the board has it, and other files are left alone.

For files with other names, loops and loudness, put `soundtrack.ini` in the folder:

```ini
volume = 80                  ; every song, in percent

[21]                         ; a song by its number (or name, where listed)
file = 05 Esaka.flac
loop = 0:12.5 - 2:47.25      ; the part that repeats: start - end (minutes:seconds, or seconds)
volume = 90
```

A song's file repeats whole unless it says otherwise: by `loop` in `soundtrack.ini`, `loop = no` to play it once, or
its own loop points: the tags many soundtrack packs have (`LOOPSTART`, with `LOOPEND` or `LOOPLENGTH`, in samples; in an
MP3, as ID3v2 `TXXX` tags), or a WAV's sampler loop. Between the end of a file that repeats whole and its beginning,
half a second of silence or more is left out. A fade-out is not: for a song that ends in one, give the part that
repeats with `loop`.

The music keeps
the game's time: pausing, the menu, slow motion, a save state, rewind and run-ahead leave it where the game is (a
playlist plays on, and waits only while the game is held). Online matches and replays stay in sync whether custom
music is on or off.

## The Neo Geo CD version's soundtrack, from your own disc

Fifteen of the games came out on the Neo Geo CD with arranged music played from the disc's audio tracks: Art of
Fighting 3, Breakers, Fatal Fury, Fatal Fury 2, Fatal Fury Special, Fatal Fury 3, Real Bout Fatal Fury, The King of
Fighters '94 (and its Team Edit), The King of Fighters '95 and '99, Samurai Shodown II and Super Sidekicks 1 to 3. For these,
the game's page has **From a Neo Geo CD…** under Sound. Choose your dump of the disc: its `.cue` sheet (the `.bin`
files beside it), a `.zip` or `.7z` holding them, or a `.chd`. The launcher has the game read the music tracks,
check them against the disc's checksums and write them as Ogg Vorbis files into a `Neo Geo CD soundtrack` folder in
the game's settings folder. It takes a minute or so, and then the folder is the game's soundtrack. You don't need
the disc after that.

The CD's music then plays where the cartridge's would. The game itself starts it, loops it and fades it out, on the
same music commands the Neo Geo CD version plays each track for. A looping track loops where the CD version loops
it, and the file joins the loop's end to its start. The sound effects and voices are still the board's. The folder
is a soundtrack folder like any other: `soundtrack.ini` in it says which music command plays which file, and
`volume` there sets how loud the music is against the sound effects. Music the CD version has no track for plays as
the board has it.

The game wants the disc named on its page (Redump's name for it). Another region's pressing with the same music
works too. A dump whose tracks are the right length but don't match the checksums is used, with a note that its
loops may be a little off.

Which track each command plays, and the loops, come from strygo's [NG+](https://arcadepatches.com/ng-plus/), which
does the same for these games on the MiSTer. The King of Fighters '99's were worked out from its disc.

## The PlayStation 2 version's soundtrack, from your own disc

Eight games can take their arranged music from the Japanese PlayStation 2 discs of SNK's NeoGeo Online Collection:

- **Garou: Mark of the Wolves**, from Vol. 1. The game never came out on the Neo Geo CD.
- **The Last Blade** and **The Last Blade 2**, from Vol. 2 (*Bakumatsu Roman - Gekka no Kenshi 1, 2*), one disc for both.
- **The King of Fighters '95, '96 and '97**, from Vol. 3 (*The King of Fighters - Orochi-hen*), one disc for all three.
- **The King of Fighters 2000 and 2001**, from Vol. 7 (*The King of Fighters - NESTS-hen*), one disc for both.

On the game's page, under Sound, choose **From a PS2 disc…** (**From a disc…** for KOF '95, which takes either disc and
sees which one it is). Give it your dump of the disc: an `.iso`, a `.zip` holding it, or a `.chd`. It works as the Neo
Geo CD's does, and the songs loop where the disc's own files say. Songs the disc has no arrangement of are left to the board.

For KOF '95 the two discs have the same recordings. The Neo Geo CD's are in better sound, but most of the fights' songs are cut at
about 160 seconds. The PlayStation 2's are whole, up to five and a half minutes long, but compressed, and those of the fights in KOF '95
to '97 are at 24 kHz, so they sound duller. The other games' are at 48 kHz. The last disc you choose is the one that plays: to
keep both, copy the `Disc soundtrack` folder elsewhere before you make the other, and pick between them with **Choose…**.

No music is included, and this project can't help you get any: use files you made from discs you own.
