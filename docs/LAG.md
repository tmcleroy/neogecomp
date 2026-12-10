# Input lag

The rule (CONTRIBUTING.md): never more lag than the board, and less where the board itself adds some.

## Controls to the picture

- **Read when the game reads them.** The host's keyboard and gamepads are read when the game reads its ports, once a
  frame in its vertical blank interrupt, not at the top of the program's loop (`port/main.cpp`).
- **Shown as soon as it is done.** A frame is handed to the screen the moment the board has made it, without waiting
  for the display's refresh where the system allows (`port/gpu_base.cpp`), except in full screen at an arcade monitor's
  mode, which is paced by the screen (`recomp-common/arcade_screen.h`). The GPU is never more than 2 frames behind the
  program (`kFramesInFlight`, `port/gpu_base.h`).
- **Run-ahead** (the Game page) takes out lag the game itself has: the port runs the game 1 to 4 frames further each
  frame, unseen, and shows that picture. The game plays exactly the same; only the picture is ahead. Auto picks as many
  as the machine has time for (`port/auto_ahead.h`). Online, rollback does this work instead.

Your screen's own delay comes on top of all of this.

### Measured

`tools/lag.sh ROMS` presses the stick at a known frame and finds the first frame whose picture differs from the same
run without the press, for each Run-ahead setting, and checks that run-ahead leaves the game's state the same. On KOF
'97's mode select (the default; `GAME`, `INTO` and `PRESS` for another game or place):

| Run-ahead | Frames from the press to the picture |
| --- | --- |
| Off | 5 |
| 1 frame | 4 |
| 2 frames | 3 |
| 3 frames | 2 |

Counted in the board's frames: with Run-ahead off it is the game's own time to answer a press on that screen.

## Sound

The sound device is asked for small buffers (256 frames unless `NEOGECOMP_AUDIO_FRAMES` says otherwise), and each
frame's sound is handed over the moment the frame is run. The stream's rate is trimmed by at most half a percent (not
heard) so that about 28 ms stays waiting as each frame's sound comes: no gaps, no growing delay. With far more waiting
(the game catching up after the host held it up) a frame's sound is left out.

`tools/audio_lag.sh ROMS [GAME...]` runs games paced as they are played, their sound handed over but not heard, and
says what waits (on average, the least and the most), the frames whose sound was left out and the times it ran dry.
