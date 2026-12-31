# Health and damage

## The player and people can be hurt (2026-12-31)

`game/Actor/HealthSystem.cpp` has the rules and knows only numbers. `game/Actor/HealthUpdate.cpp` connects them to instances. Addresses are of the retail executable.

From retail:

* **Values** (0x666560) are in the tune data of an object at 0x2A0, for families 3 (player) and 0x53 (people), and read by `readHealth` in `cdcResource/CharacterData.cpp`. The player has 100, gets it back 6.5 s after the last damage at 100 in 25 s, and takes less when under 40 %. People have 100 as a rule and don't recover.
* **Levels** can give a person their own health and make them invulnerable or immortal (`IntroDataNpc` 0x5C and 0x60).
* **Damage** (0x668890, 0x667200): the amount times the resistance to its type (27 factors, base data 0x2C, 0x6E89D0), divided by a factor of the difficulty (global data 0x418, one block each for easy, normal and hard). Health above the maximum goes first. Types 7, 11, 12 and 1A (hexadecimal) knock people out, 15 and 16 take nothing. Who is immortal keeps 0.1.
* **Healing** (0x667C70) goes on above the maximum, up to 100 more for the player.
* **Falling** (0x665E10) hurts from a height of 1580 and kills from 2528, about 5 and 8 m. The first of 16 points between them is not a number in the installed file, so the lowest falls do nothing.
* **Scripts**: `actor` 104 to 111 and 113 (kill, damage, invulnerable, immortal, died, alive, unconscious). Graphs can make the player invulnerable.

Not from retail:

* Who dies as the player sees the picture go black, and the level starts again at the last spawn point with full health. Retail loads a save. Objectives and values of scripts stay as they are.
* Health is a number in the lower left corner. The authored health movie stays hidden, since nothing can send it a value.
* The instance window has buttons to hurt, heal and kill somebody.

Missing:

* Weapons and everything else that hurts, except falls and scripts. So there are no hits on a part of the body either (global data 0x49C has factors for the head and others).
* People who die or are knocked out fall over, but not as a ragdoll ([MOVEMENT](MOVEMENT.md)), and fall silent. No graph, script or other person is told.
* Upgrades of the player against damage: only what is installed is known, not the values.
* The effects on the screen and the sounds of damage, energy, and the script type `health`.
* `actor` 112, whose meaning is unknown.

Tests: `health` (rules, falls, resistances, difficulty, reading both widths, malformed objects), and more in `values`, `intro_data` and `globals`. CTest: 44/44 x64 and 46/46 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 41/41 and 43/43. An offline script followed the same offsets in the installed objects with names of people, and the player: all 82 fit, 81 have their resistances in their own file and one has none. The game was not run: falls, death and the restart are only compiled.
