<p align="center"><img src="bilder/banner-liesmich.en.webp" width="100%" alt="How it runs: build and run. On the right, the figure on the stairs of the test track."></p>

# Build and run

*[Auf Deutsch lesen](LIESMICH.md)*

The game is built with Unreal Engine 5.9. What it is about is on the [front page](README.en.md). Right now you run: a figure walks, jogs, sprints and jumps across a test track with a slalom, a ramp, stairs and a gap. Next to it there is a dark washroom with an open fuse box. Plug the wire in right and the first lamp comes on.

<h2><a id="controls"></a><img src="bilder/look/liesmich-1.en.webp" width="100%" alt="Controls"></h2><!-- ## Controls -->

| What | Keyboard and mouse | Gamepad |
|---|---|---|
| Run | W A S D or arrow keys | left stick, push it lightly to walk |
| Look around | mouse | right stick |
| Sprint | hold left Shift | hold right trigger, or press the left stick |
| Walk | hold left Ctrl | |
| Jump | space bar | bottom button |
| Back to start | R | left special button |
| To the washroom | L | |
| To the fuse box and back | E, back also with Escape | |
| Pull a wire, at the box | hold left mouse button | |
| Switch figure, only with the character meshes | F | |
| Reload the table | T | |
| Quit | Escape | |

<h2><a id="tune-the-running-no-code-needed"></a><img src="bilder/look/liesmich-2.en.webp" width="100%" alt="Tune the running, no code needed"></h2><!-- ## Tune the running, no code needed -->

**Training:** The row `Training` goes from 0 to 100. Untrained he runs 7 m/s, fully trained 10 m/s for a while. How long is set in the rows that start with `Puste`. After that he keeps his normal sprint until he has caught his breath.

All values are in `Content/Daten/Bewegung.csv`, one per row, each with its unit and an explanation (in German). In the packaged game the file is at `Paket/Windows/IgoultraUniversum/Content/Daten/`. Change a value, save, press T in the game. Comma and dot both work as decimal separators.

When you package again, the tool asks whether your changed table should win. It always makes a backup.

<h2><a id="build-and-test"></a><img src="bilder/look/liesmich-3.en.webp" width="100%" alt="Build and test"></h2><!-- ## Build and test -->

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

<h2><a id="without-characters"></a><img src="bilder/look/liesmich-gruen.en.webp" width="100%" alt="Without characters: Add the flag --ohne-figuren to every command except bauen."></h2><!-- ## Without characters -->

The character meshes and their skeleton are not in this repo. So add the flag to every command except `bauen`:

```
python werkzeug/igu.py test --ohne-figuren
python werkzeug/igu.py paket --ohne-figuren
python werkzeug/igu.py clip --ohne-figuren
```

A block of the right size stands in. It runs, sprints and jumps, but has no arms or legs. Some of the 33 tests therefore only report "skipped" (`übersprungen`), because without a character there are no feet and hands to measure. The motion clips in `Content/Bewegung/` need the skeleton and stay unused.

Tested on 19 December 2026 with a fresh clone on our own machine: building, testing, packaging and one lap in the finished game. `start` and `probe` have not been run that way yet. For the state of 20 December 2026 with the washroom, this check is still to come.

You need no files from Epic apart from the engine itself. We are not allowed to share them, so there are none in here.

<h2><a id="where-the-motion-comes-from"></a><img src="bilder/look/liesmich-4.en.webp" width="100%" alt="Where the motion comes from"></h2><!-- ## Where the motion comes from -->

Standing, walking, running and sprinting are based on recordings of real people: Open Motion Project, ACCAD, The Ohio State University, licence [CC BY 3.0](https://creativecommons.org/licenses/by/3.0/). We transferred them to our skeleton, smoothed them and cut them into loops. Details are in `Quellen/ACCAD_OpenMotion/HERKUNFT.md`.

Jumping comes from the "Universal Animation Library" by Quaternius, CC0, see `Quellen/Quaternius_UAL1/HERKUNFT.md`. Stride length, stride rate, foot placement and hands are calculated by the game itself, and in the sprint the arms and chest as well.

<h2><a id="licence"></a><img src="bilder/look/liesmich-5.en.webp" width="100%" alt="Licence"></h2><!-- ## Licence -->

Our own code: Apache 2.0, see `LICENSE`. Story, names, characters and everything in `bilder/`: all rights reserved. Unreal Engine belongs to Epic Games and has its own licence.
