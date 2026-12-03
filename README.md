# endless-edit

An editable version of the OP-1 field's **endless** step sequencer, as a pack for [open-field](https://github.com/LaP0573/open-field).

You enter notes exactly like in endless, but you can also **see** every step, move a cursor through the sequence, take notes away, and pick a note up and move it to another step without entering the whole sequence again. The screen shows no pitch, only the steps: bar lines, beats, and where each note lands, so you can see which step is on the beat.

![The sequence: notes on their steps, held notes as one bar, a chord as a taller mark, the recorded loop on a lighter ground](screenshots/sequence.png)

> Screenshots are drawn on a computer by `tests/render.cpp` using the same drawing code (`screen.h`) the pack runs on the device. The OP-1 field screen is 480x224; the images are shown at 2x.

## Status

Early and experimental. Version 2 (step entry) has been tried on an OP-1 field. Versions 3 to 7 (the free cursor, scrolling rows, moving notes, note value, chords, the movable end, the playhead, the marked beat under the cursor, the play mode) are built and pass the host tests, but have **not been tested on the device yet**. Use at your own risk; see [Safety](#safety).

## What you see

- The steps in rows of **three bars**, read left to right, top to bottom. A bar is always four beats.
- A small dot per step, a bigger dot on each beat, a white line at each bar, and a small tick above each beat so the beats stay visible under a long note.
- A note is an orange mark on its step. A note held over several steps is **one** continuous bar. A chord is a taller mark (2 px more per note).
- The recorded sequence (its length, which is the loop that plays) stands on a **slightly lighter ground**.
- The cursor is a white mark under its step. When it stands on a beat or on a bar's first step, that beat's tick or that bar line turns light orange, so you can see where you are. The big number is the cursor's step (or the step playing).
- While the sequence plays, the step playing is highlighted (a light cell with a white line above it), and the rows follow it.
- Bottom left, small: the play mode, `last key` or `all keys`.
- The rows follow the cursor: when it moves past the last row, everything scrolls up one row.

## Controls

Entering works like the built-in endless sequencer:

| Action | Result |
| --- | --- |
| **shift** + key | Writes that note on the cursor's step; the cursor moves on when you let go |
| **shift** + several keys together | A chord: every key pressed while the first is held lands on the same step (up to 6 notes) |
| **shift** + key held, then **>** (right arrow) | Makes the note one step longer for every press (one continuous note) |
| **shift** + **>** | A rest on the cursor's step |
| **shift** + **<** | Takes the last step away |
| A key without shift | Plays the sequence while held, transposed so the first note (the lowest of a chord) is the key's note. Nothing plays by itself. What more keys held do is the play mode |

Editing added by endless-edit:

| Action | Result |
| --- | --- |
| **Blue knob** | Moves the cursor, through empty bars too (up to 1024 steps). A note entered past the end makes the sequence that long |
| **shift** + blue knob | Takes away every note the cursor passes |
| **shift** (press and release alone) | Takes away the note under the cursor |
| **Click the blue knob** on a note | Picks the note up. Turn the blue knob to move it, click again to put it down |
| **Third (grey) knob** | Moves the end of the sequence (its length: the loop and the lit part), a step at a time, at any time, even on an empty sequence. Removing notes leaves the steps lit; only the end, entering past it or shift + < changes the length |
| **Second (ochre) knob** | Note value (step length): 1/4, 1/8, 1/8T, 1/16 (default), 1/16T, 1/32. The steps stay; only their length changes |
| **shift** + ochre knob | Play mode: left = `last key` (default: the key pressed last transposes the one sequence from the next note on), right = `all keys` (every key held plays its own transposed copy at the same time; a key let go stops its copy; all copies share 6 voices) |

Moving a note: while it is picked up it is shown dimmed where it stands (and still plays there) and white where it will land.

![A note picked up: dimmed where it stands, white where it will be put down](screenshots/move-note.png)

![Playing: the step playing is highlighted and the number follows it](screenshots/playing.png)

Changing the note value redraws the grid (a bar holds 4, 8, 12, 16, 24 or 32 steps) and shows the value's name for a moment.

![Note value 1/8: eight steps a bar](screenshots/note-value-1-8.png)
![The note value's name after turning the ochre knob](screenshots/note-value-name.png)
![Play mode all keys, shown at the bottom left](screenshots/play-mode.png)

The sequence, its cursor and its note value are saved per instrument (synth and drum) in the pack's own folder on the device and come back after a restart.

## Install

You need an OP-1 field with open-field installed (firmware 1.7.3). Read open-field's own documentation and warnings first.

1. Download `endless_edit.pack` from the [releases](../../releases) page (or build it, below).
2. Open the open-field installer at https://lap0573.github.io/open-field/ in Chrome and connect the OP-1 field over USB.
3. Under **packs**, press **+** and choose `endless_edit.pack`, then follow the installer.
4. On the OP-1 field, choose **endless_edit** as the sequencer (it is added at the end of the sequencer list for synth and drum).

## Safety

Packs run native code with full access to the device's storage. Keep a backup of your own firmware (`os-1.7.3-yours.ldr`) somewhere other than the computer you install from. If something goes wrong, **hold help while the OP-1 field starts** for safe boot: no packs are loaded and disk mode works. See open-field's documentation for recovery.

## Build

The pack is built with open-field's tools. `recipe.json` names its sources from inside open-field as `../../endless-edit/...`, so put the two repositories like this:

```
workspace/
  upstream/open-field/     (git clone https://github.com/LaP0573/open-field upstream/open-field)
  endless-edit/            (this repository)
```

Install the toolchain as open-field's build documentation describes, then, from `workspace/upstream/open-field/`:

```
python3 -I tools/pack_build.py card   --recipe ../../endless-edit/recipe.json --out ../../endless-edit/endless_edit_card.s
python3 -I tools/pack_build.py build3 --recipe ../../endless-edit/recipe.json --profile profiles/op1f-1.7.3.json --out "$PWD/../../endless-edit/out/endless_edit.pack"
python3 -I tools/pack_build.py check  --pack "$PWD/../../endless-edit/out/endless_edit.pack"
```

`out/` must not exist before a build.

## Tests

The sequencer logic, the screen and the file format are plain C++ with no device calls, tested on the computer:

```
tests/run.sh            # all
tests/run.sh seq        # one of: seq, screen, store
```

Draw the screen to an image: `c++ -std=c++11 -o render tests/render.cpp && ./render out.ppm [m|s|a|b|l|p|0-5[n]]` (m: a note picked up, s: scrolled, a: play mode all keys, b/l: cursor on a beat/bar line, p: playing, 0-5: a note value, n: its name shown).

## Files

| File | What it is |
| --- | --- |
| `seq.h` | The sequence: entering, editing, moving notes, note value, playing, play mode |
| `screen.h` | The page (480x224), drawn through a painter shared with the host renderer |
| `store.h` | The saved file (`EED5`, chords and play mode included; older `EED4`, `EED3` and `EED2` files are read too) |
| `endless_edit.cpp` | The pack: open-field's level-5 sequencer callbacks, keys, knobs, saving |
| `recipe.json`, `endless_edit_card.s` | Pack recipe and its generated card |
| `tests/` | Host tests and the renderer |

## License

MIT, see [LICENSE](LICENSE). Built on [open-field](https://github.com/LaP0573/open-field) (MIT, © open-field contributors); the pack started from its `examples/echo`. Not affiliated with teenage engineering. OP-1 is a trademark of teenage engineering.
