# Measuring the running retail

## When

[Comparing functions](COMPARE.md) shows that a calculation of ours is the same as that of retail. It cannot show what the calculation is given, whether retail uses it, or what comes before and after it. For that, somebody plays retail and a script writes down what happens.

| Question | Use |
|---|---|
| Is the calculation right, for every input? | [Compare](COMPARE.md) |
| Are these the values, and is this the function, that the game uses? | Measure |
| How fast, how far, how long does something happen in the end? | Measure |
| Does it look and sound right? | Play both |

## How

Once: the workspace of [tools/research](../tools/research/README.md). Of that, this needs only `workspace.txt` and no packages. Windows, and the Director's Cut of 2013 without mods that change the exe.

```
cd tools/research/measure
python measure.py record
```

1. Start the game and load a place with room, without enemies. A street of Detroit is good.
2. Do what the list in the console says, each thing twice or more. A beep says that one is done for the first time.
3. End the game, or press Ctrl+C in the console. The table is the result.

`--markdown` gives the table for a pull request or a topic file. `measure.py report` shows the newest recording again, and `measure.py report FILE FILE` several as one. `--note "both sprint augmentations"` writes down what is special about a recording.

| Column | Meaning |
|---|---|
| Measured in retail | The middle of all values |
| Times | How many were within 15 % of it |
| Range | The smallest and largest of those, and the others: somebody also walks slowly, or jumps below a ceiling |
| Value it has loaded | What the game holds in its memory, if it has such a value. Both should agree |

The script only reads. It writes nothing into the game, presses no keys and does not watch the keyboard: it reads the input that the game has made of keys or a controller, so other key bindings work too.

## Good recordings

* Walls are noticed and left out, but every metre of room helps. Sprinting until the end takes 20 m.
* Push a stick of a controller all the way. Halfway counts as walking slowly, and anything between is left out.
* Do not turn while jumping out of a sprint. Steering in the air cannot be told apart from it.
* Play with 100 frames per second or more. Slowing down takes 0.04 s, which is too short for 60.
* Augmentations change the values. Make a recording without them, and one of its own with them.
* One build, one level and one person are little. Say what was used.

## More than walking

`--also NAME=PLACE` records any value of the game in every frame, and the report says which values it had:

```
python measure.py record --also moves=controller+0x90:i --also slopes=object+0x7A0:f
```

A place is an address as Ghidra shows it, `[..]` is what a pointer leads to, and `player`, `instance`, `object`, `actor`, `controller`, `physics` and `info` are known places (`PLACES` in `game.py`). At the end is how to read it: `f` a float, `i`, `h` and `b` whole numbers of 4, 2 and 1 bytes. The recording is a CSV file with one line for each frame, for a spreadsheet or a script of your own.

To add a measurement to the report:

1. Add a line to `WANTED` in `movement.py`: name, unit, what to do in the game.
2. Give its values from a method of `Movement`. It gets the frames during which the input stayed the same.
3. If it needs more of the game, add a column to `COLUMNS` in `game.py`, and to `LOADED` if the game holds the value itself.
4. Add a case to `tests/measure_retail.py`. Its player is made up and has other values than retail, so that nothing can pass by knowing them.

## What to do with the result

* Put the table into the topic file, with the build and the level, and mark the finding as seen in the running game.
* Keep the recording in the workspace. It does not belong into the repository.
* If compared functions and a measurement do not agree, something before or after the function is missing.
