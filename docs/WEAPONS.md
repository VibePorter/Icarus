# Weapons

## The arms and the pistol are seen (2026-12-31)

The arms of the player hold the pistol in front of the camera. It is taken out, shoots, reloads and is put away with the animations of the game. `game/Weapon/WeaponMotion.cpp` decides which movement is shown and knows only times. `game/Weapon/WeaponModel.cpp` makes the poses and draws. `cdcAnim/PoseMatrices.cpp` turns a pose into matrices without an instance. The instance of the player stays hidden.

From the installed files:

* **Arms** are in the model of the player. Its parts have a number (PrimGroup +0x20): 1 is the arms as the player sees them, 2 the body as others do.
* **Pistol**: `weapon_pistol_equip`. Part 0 is the plain pistol. The others are upgrades, silencer, laser and cartridge, and are left out.
* **Animations** are those of this object, 297 of them, made for the bones of the player. Number 86 is the only complete pose for standing. Drawing (89), shooting (91), putting away (93), resting (94) and reloading (95) only hold movement, which is added to it. The pistol has its own for each: 1 to 4, 260 for a slide that stays back, and 296 for reloading while there are rounds left.
* **Hand**: the pose places the pistol where bone 149 of the player is, to a thousandth of a unit.
* **Eyes** are bone 92, at a height of 521.5. The poses for looking straight up and down (874 and 877) turn the pistol around that point.
* **Adding** movement as the sum of the stored rotations, as AnimAdditiveNode does, fits these two poses best: the hands are at most 26 units from a plain turn around the eyes, with the two other orders 61 to 103.

Assumed:

* The arms are fixed to the camera. Retail has poses for looking up and down, and probably blends them.
* The arms are drawn with the field of view of the level.
* It cannot shoot until the animation of drawing has ended, 1.0 s.

Missing:

* The animations for walking, running, sprinting, jumping and crouching exist but are not used, so the arms do not sway.
* Muzzle flash, cartridges, magazine on the floor, iron sights and cover.
* Close to a wall the pistol may go into it.
* The ends of two rods of the slide stay behind the pistol while it is back. The animation moves them that far, but this was not compared with retail.

### Checks

Tests: `weapon` has the movements and the matrices now. On macOS, in a copy without the stop for other systems and with stand-ins for functions of Windows, 41 of 43 tests pass. `archive` and `archive_loader` need more of Windows and were not built.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1` also fails if the arms are not drawn. It passed in `det_sarifhq_rail_tutorial` and `det_city_sarif`. Pictures of drawing, shooting, reloading and putting away in `det_city_sarif` were looked at. The menu modes `newgame`, `back`, `exit`, `pause`, `pause-mouse` and `objectives` and the run of the first level passed.

Not run: Windows, Linux and 32-bit builds, and other models of the player than that of these levels.

## The player can shoot a pistol (2026-12-31)

The left button of the mouse fires, R reloads, H draws and holsters. `game/Weapon/Weapon.cpp` has the rules and knows only numbers. `game/Weapon/WeaponUpdate.cpp` connects them to the level, the items and the sounds. `game/Actor/BodyParts.cpp` says where it hurts more. Addresses are of the retail executable.

From retail:

* **Settings** are in `primaryweaponsettings_database.drm`, which is now loaded with the other databases, and read as `dtp::WeaponSettings` (`game/dtp/weaponsettings.h`). The pistol (data 7811) has 10 rounds, 0.4 s between shots, 12 damage of type 1 and a range of 40 m. Damage does not fall off.
* **Rounds** come from pickup 1532, the pistol is pickup 1531. A new weapon is full (0x74D150) unless the level says how many rounds are in it. When it is empty it reloads by itself (settings 0x18).
* **Reloading** takes 1.8 s, the length of `wpn_reload`. Its effects give the sounds and their frames.
* **Spread** (0x74D450, 0x74F0C0, 0x7522C0, 0x761AA0) grows from 1 to 8 percent of the picture with each shot and comes back. A bullet falls into one of seven rings, mostly the inner ones.
* **Parts of the body** (0x6661A0): the object of a person lists the segments of each part (base data 0xA0). The global data (0x49C) has a factor for each part, 2.5 for the head and 1 for the others. The person's own (tune data 0x4DC) are added: 5 more for the head of civilians, 100 for that of guards. Headgear can replace the factor of the head.
* Resistances and difficulty apply as for all damage ([HEALTH](HEALTH.md)).

Assumed:

* The new rounds are in the weapon when the animation ends. Retail may add them earlier.
* Spread is measured from the middle to the upper edge of the picture.
* Part 3 is the head for headgear. Retail looks it up in a table that was not followed.
* A shot stops at the first thing that also stops a look, so glass and thin walls may differ.
* The sound of the empty trigger is that of the revolver, which the files of the pistol name.
* The ids of the data are constants. Retail finds them through the item.

Not from retail:

* The number of rounds in the lower right corner and four lines around the reticle, which show the spread.
* A level that is loaded directly with `--scene` gives the player a pistol and 40 rounds if its spawn point has none. New Game does not: the first level begins without a pistol.
* The console says what each shot hits.

Missing:

* Muzzle flash, recoil of the view, bullet holes, blood, pushing bodies.
* All other weapons, upgrades, the silencer, iron sights, and spread from walking and crouching.
* Nobody hears or notices a shot, and nobody shoots back. People keep standing until they fall.
* Sounds have no place in the world, and a sound that is not loaded yet is left out.

### Checks

Tests: `weapon` (rounds, reloading, spread, parts of the body, reading and malformed objects), and more in `dtp_layout` and `global_layout`. On macOS, in a copy without the stop for other systems than Windows: 37 of 43 tests pass and the other six need `windows.h`. `global_layout`, `object_construct` and `level_layout` pass too with stand-ins for four functions of Windows. The archive and queue tests were not run.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1 ./dxhr --scene det_sarifhq_rail_tutorial` looks for people and presses the button of the mouse through SDL events. A wall stopped the shot at somebody behind it. One person died of a shot at the body (factor 1), another of one at the head (factor 7.5). Then the pistol was emptied into the floor with four reloads. With `ICARUS_SCENE_CAPTURE` it also saves pictures. The level is black there, because its opening story fades out; `det_city_sarif` shows the people, the reticle and the rounds.

It was also tried by hand in `det_city_sarif` on macOS and found to work.

Not run: Windows, Linux and 32-bit builds.
