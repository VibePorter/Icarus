# Research tools

Tools for reading the retail `DXHRDC.exe` and the archives of the game, and for comparing our functions with it. They need your own copy of Deus Ex: Human Revolution Director's Cut. Nothing from the game is in this folder.

## The rule

Everything that comes from the game stays in a **private workspace outside of the repository**: the exe, the Ghidra project, exported code, generated lists, dumps, and logs. Never commit, upload or share it. The scripts refuse a workspace inside of the repository.

## Setup

Made for Windows with Python 3.10 or newer.

1. `pip install capstone unicorn`. Unicorn is only for the comparison.
2. Make a folder for the workspace. Put its path into `workspace.txt` next to this file (git ignores it), or into the variable `ICARUS_RESEARCH`.
3. In the workspace, `game.txt` holds the folder with `BIGFILE.000`. Copy `DXHRDC.exe` into the workspace, as Ghidra does not accept a path with parentheses. The addresses here are those of the Director's Cut exe of 2013 (11,915,312 bytes) without changes; another version will not fit.
4. Get Ghidra (used: 12.2) and a JDK it accepts (used: Temurin 25). Unpack them into the workspace, or set `GHIDRA_HOME` and `JAVA_HOME`.
5. Run these here, with `PYTHONUTF8=1`:

```
python names.py            what our source and docs say about addresses
python ghidra.py import    once: a new project, analyzed. Takes long
python ghidra.py export    decompiled code as text, in ghidra-export
python natuse.py           once, a few minutes: what scripts of all levels call
python natobj.py           the same for objects
python nattable.py         all native functions of scripts, and the to-do list
python classnames.py       names from the class information of the exe
python ghidra.py export    again, now with all names
python progress.py         what is known, and how sure
```

Builds go to the folder `out` of the workspace, or to `ICARUS_BUILD`. The C++ build tools are found by themselves; `VCVARS` overrides that.

## Looking things up

* `lookup.py WHAT...`: start here. Everything known about an address, name, class, native function (`"actor 117"`) or text. `-c` leaves the code out, `-o` adds our source.
* `c.py ADDRESS...`: only the decompiled code, short. `fn.py ~ADDRESS` or `START-END`: disassembly.
* `exe_read.py CLASS`, `classes.py CLASS`: vtables.
* `archive.py UNIT [ID...]`: sections of a level or object. `findsec.py ID TYPE`: which archives have a section. `dname.py HASH`: the name of an entry.
* `scdis.py UNIT ID [FUNCTION]`: byte code of a script.
* `aisurvey.py LEVEL`, `aisense.py OBJECT`: people, sight, hearing and combat data.
* `logsum.py LOG...`: what a play test reached and lacked, from saved console output.

The decompiler is often wrong about types, `this`, floating point on the x87 stack and functions that return in several registers. Check details with `fn.py`.

## Comparing with retail

`python compare/compare.py [name...] [-n cases] [--seed n] [--no-proof]` runs functions of the exe in an emulator, and ours with the same inputs. It shows the smallest input with a difference, and ends with code 0 if there is none. All functions take about a minute.

* `functions.py` describes each function: address, arguments, memory, inputs, allowed difference, and a mistake to put into ours as a proof that it is noticed. Add new ones there and to `ours.cpp`, which includes our real source files.
* `retail.py` is the exe in memory. Anything that a description does not name stops with an error.

When to compare, and the results: [docs/COMPARE.md](../../docs/COMPARE.md).

## Measuring the running retail

`python measure/measure.py record` reads the memory of the game while somebody plays, lists what is still to be done, and ends with a table of speeds, times and heights. `python measure/measure.py report [FILE...]` shows it again. Needs Windows and no packages. Recordings go to `recordings` of the workspace.

* `movement.py` finds the values in the frames, without the game. `game.py` has the addresses and reads them.
* `--also NAME=PLACE` records any other value.

How to make a good recording, and how to add to it: [docs/MEASURE.md](../../docs/MEASURE.md).

## Building

`python build.py tests` builds and runs the four suites (x64 and x86, each with and without AddressSanitizer). `python build.py game [x64|x86]` builds the game. The checkout must not be below Program Files.

## Files that are kept here

| File | Contents |
|---|---|
| `notes/layouts.tsv` | Fields of classes, for Ghidra. By hand |
| `notes/natives_notes.tsv` | Meanings of native functions. By hand |
| `notes/libraries.tsv` | Address ranges of library code, not worth researching. By hand |
| `notes/seen.tsv` | Not there yet: address, date and what was seen in the running game. By hand |
| `status/natives_todo.tsv` | Native functions that the first level calls and Icarus lacks, most used first. By `nattable.py` |
| `status/progress.tsv` | Functions that our source or docs name, and how sure each is. By `progress.py` |

Calls are counted in the code of the scripts. That does not say that they run. The full list of native functions, `natives.tsv`, is made in the workspace.
