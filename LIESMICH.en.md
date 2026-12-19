<p align="center"><img src="bilder/banner-liesmich.de.webp" width="100%" alt="Build and run. On the right, the figure on the stairs of the test track."></p>

# Build and run

*[Auf Deutsch lesen](LIESMICH.md)*

The game is built with Unreal Engine 5.9. What it is about is on the [front page](README.en.md). Right now you run: a figure walks, jogs, sprints and jumps across a test track with a slalom, a ramp, stairs and a gap.

## Controls
| What | Keyboard and mouse | Gamepad |
|---|---|---|
| Run | W A S D or arrow keys | left stick, push it lightly to walk |
| Look around | mouse | right stick |
| Sprint | hold left Shift | hold right trigger, or press the left stick |
| Walk | hold left Ctrl | |
| Jump | space bar | bottom button |
| Back to start | R | left special button |
| Reload the table | T | |
| Quit | Escape | |

## Tune the running, no code needed
**Training:** The row `Training` goes from 0 to 100. Untrained he runs 7 m/s, fully trained 10 m/s for a while. How long is set in the rows that start with `Puste`. After that he keeps his normal sprint until he has caught his breath.

All values are in `Content/Daten/Bewegung.csv`, one per row, each with its unit and an explanation (in German). In the packaged game the file is at `Paket/Windows/IgoultraUniversum/Content/Daten/`. Change a value, save, press T in the game. Comma and dot both work as decimal separators.

When you package again, the tool asks whether your changed table should win. It always makes a backup.

## Build and test
You need:
- Windows, Unreal Engine 5.9 and Visual Studio 2022 with C++ (compiler 14.44.35211 or newer from that line)
- Python 3, and ffmpeg on the search path for `start`, `probe` and `clip`
- at least 50 GB of free disk space, 60 GB for `clip`. Below that the tool stops
- at least 4.5 GB of free memory for packaging, 3.5 GB for testing

```
python werkzeug/igu.py bauen      build the editor version
python werkzeug/igu.py test       run the tests without a window
python werkzeug/igu.py paket      build the finished game into Paket/
python werkzeug/igu.py start      start the finished game as if double-clicked, take a picture, quit
python werkzeug/igu.py probe      an autopilot runs the track, the frame rate is measured
python werkzeug/igu.py clip       the same lap as a video
```

If Unreal lives somewhere else, set the environment variable `IGU_UE` to the folder `UE_5.9`.

The properties of `cl.exe` show which compiler version is really installed. The folder name `14.44.35207` stays the same for newer versions.

Run only one build at a time. `paket` does not wait for another one, it stops.

**Not tested yet:** building and starting on somebody else's machine, the shipping version, and a real gamepad in hand.

## Without characters
The character meshes and their skeleton are not in this repo. So add the flag to every command except `bauen`:

```
python werkzeug/igu.py test --ohne-figuren
python werkzeug/igu.py paket --ohne-figuren
python werkzeug/igu.py clip --ohne-figuren
```

A block of the right size stands in. It runs, sprints and jumps, but has no arms or legs. Eight of the 25 tests therefore only report "skipped" (`übersprungen`), because without a character there are no feet and hands to measure. The motion clips in `Content/Bewegung/` need the skeleton and stay unused.

Tested on 19 December 2026 with a fresh clone on our own machine: building, testing, packaging and one lap in the finished game. `start` and `probe` have not been run that way yet.

You need no files from Epic apart from the engine itself. We are not allowed to share them, so there are none in here.

## Where the motion comes from
Standing, walking, running, sprinting and jumping come from the "Universal Animation Library" by Quaternius, CC0, see `Quellen/Quaternius_UAL1/HERKUNFT.md`. Stride length, stride rate, posture, arms and hands are calculated by the game itself, based on measurements of real runners.

## Licence
Our own code: Apache 2.0, see `LICENSE`. Story, names, characters and everything in `bilder/`: all rights reserved. Unreal Engine belongs to Epic Games and has its own licence.
