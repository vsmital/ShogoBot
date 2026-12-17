# Settings file and frame times (2026-12-17, version 0.1.2)

## Settings

A player set `skill = 1` in `%LOCALAPPDATA%\shogobot\shogobot.ini`, but the zip's own file beside the DLL won. Now as in kpcbot and OpenBlood2: the zip has only `shogobot.ini.example`, and the file in the user's folder is the only one read. Tested from the package with a leftover `skill = 5` file beside the DLL:

| Case | Bots, skill |
|---|---|
| The player's file | 4, 1 |
| No file | 4, 3 (built in) |
| The player's file, `--bots 2 --skill 2` | 2, 2 |
| A bad line | 4, 3; file and line in the log |

The log now gives the bots and skill in use.

## Frames

The player found the game sloppy and suspected dgVoodoo. Copy of the game with the player's game and dgVoodoo settings (1440x900, 60 Hz display, player standing still), COMM2:

| Run | Result |
|---|---|
| Hosted, 4 bots | 60.0 fps, 99% of frames within 17.2 ms; bots take 7 ms a second |
| Hosted, no bots | the same |
| Hosted, first seconds of a map | 35 fps while our navigation thread ran; 57.5 fps with that thread at idle priority |
| Joined to a dedicated server, `UpdateRate` 20 | 60 fps; 19.9 updates a second, others stand still 6% of the time |
| The same, `UpdateRate` 60 | 60 fps; 58 updates a second, others stand still 10% of the time, in shorter stops |

With dgVoodoo's `FullScreenMode = true`, a hosted game that loses the focus minimises itself and pauses, server and bots too (3 of 4 runs where the window was in the background).

The game did not draw a frame without dgVoodoo's `DDraw.dll` in the one run tried.

## Mouse delay

The player then said it is the view and the mouse that lag. Same copy, dgVoodoo full screen on a 60 Hz display, sharp synthetic turns, time until a screen capture changes (so it includes the capture's own delay), COMM2, 22 to 36 turns a run, medians:

| Setup | No bots | 4 bots |
|---|---|---|
| As the player has it | 83 ms | 100 ms |
| dgVoodoo `FPSLimit = 59` | 17 ms | 50 ms |
| `MaxFPS` 57 or 60 in autoexec.cfg, `TripleBuffer` 0, D3D11 output, `flip_discard`, `FullScreenMode = false` | 83 ms | |

Frames queue up when the game is held to the display's refresh; just below it the queue stays short. `MaxFPS` left the rate at 60.0, not explained. Fractional `FPSLimit` values did not work (60.0 fps).

`inputrate` (autoexec.cfg, 30 by default) does not change that delay, but how even the view is: for a steady hand movement the view moves 0.7 to 1.7 times the right distance from frame to frame and drifts on about 30 ms at 30; nearly even, about 10 ms, at 1.

## Open

- The player has not confirmed the cure yet.
- Why bots add to the measured delay: not looked into (one run of each kind per setup, the scene differs).
