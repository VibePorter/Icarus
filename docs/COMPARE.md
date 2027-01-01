# Comparing functions with retail

## When and how

This is step 4 of the workflow in [AGENTS.md](../AGENTS.md). A run of all functions takes about 25 seconds. The work is in connecting a function once.

It fits calculations with clear inputs and results. It does not fit code that needs the running engine (levels, collision, sound output, rendering), or behavior that is our own design. Those need the game.

For each function:

1. Describe its address, calling convention, arguments and memory. Replace calls into the engine by stubs.
2. Call ours from the source files of the checkout, not from a copy.
3. Choose inputs in the range that the game uses, and add edge cases: zero, limits, huge values, infinity, NaN.
4. Run 100000 inputs for x64 and for Win32, then again with two other seeds. Repeat some with the x87 in 24-bit mode.
5. Put a mistake into ours on purpose. If the run does not notice it, the comparison is worth nothing.
6. Read the callers on both sides. A function that matches says nothing about what it is given.
7. Write down the result here: same, fixed, or which differences stay and why.

Run all functions again after changing one of them.

## Waiting for a comparison

These were read in retail and have synthetic tests, but were not compared:

| Ours | Retail |
|---|---|
| `StepNoise::Radius`, its curve | 0x461820 |
| `dtp::ReactionCurve::Seconds` | 0x64A970 |
| `SightShape::Contains` | 0x648CC0 |
| The rings in `Weapon::SpreadOf` | 0x761AA0 |

## Four functions (2027-01-01)

A local tool runs single functions of the 32-bit retail executable in an emulator (Unicorn 2.1.4) and ours, from the source files of this checkout, with the same inputs. The game is not started. The tool needs the executable, so it is not part of this repository.

| Function | Retail | Result |
|---|---|---|
| `lineHitsTriangle` | 0x48F920 | Same, after a fix |
| `logarithm` of a face rotation | 0x466480 | Same, after a fix |
| `vary`, with the random numbers of 0x6010D0 | 0x5F00E0 | Same, nothing changed |
| `SoundPlexStitching::FindSwitch` | 0x5F8A90 | Same, after a fix. FMOD is replaced by stubs |

"Same" means 100000 inputs each for x64 and Win32 with a fixed seed, and again with two other seeds, within a small allowance for rounding. None is needed for FindSwitch. A quarter of them also ran with the x87 in 24-bit mode, which a DX9 renderer can leave behind; FindSwitch may then be 2 ticks of 1/48000 s off. A mistake put into each of ours on purpose was noticed.

Fixed, each with a synthetic test that fails without the fix:

* A line hit a triangle if the sums overflowed to something that is no number. Retail finds no hit. Only absurdly long lines can do this.
* Turns of a face bone below 0.86 degrees are none in retail, ours turned them. For a negative w retail turns the long way round. This alone would have spoiled every face, because retail turns all signs around before (0x4665A0) and ours did not. Both are as in retail now.
* The end of automatic fire was often one tick off, as ours rounded where retail cuts off, and chose another point at the very end of a round.

Differences that stay:

* With infinite inputs, retail sometimes gives NaN where ours gives a number: the unused w of a normal, and a varied volume.
* Retail never returns from FindSwitch if all points have the same time and have passed. Ours does.
* Read in the code only: the caller of FindSwitch (0x7711F0) takes the wave of the point before if the chosen one has a window. Ours takes that of the point itself. All 19 shipped Stitchings have the same end wave at all points, so it makes no difference there.

Not checked: the callers of these functions, which were only read (that 0x4665A0 turns the signs around was also seen in the emulator), what FMOD does with the times, and anything in the running game. The DX9 setting was read in the code, not followed to where the device is created.

Checks: MSVC 2022, RelWithDebInfo, Rust off. All configured tests pass: 49 for x64, 51 for Win32, and 45 and 47 with AddressSanitizer. The game builds for both widths. Linux was not run.
