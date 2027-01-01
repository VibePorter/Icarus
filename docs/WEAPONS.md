# Weapons

## The first level has the combat rifle (2027-01-01)

Correction: an earlier version of this page said that the scripts of the first level give a pistol. They do not. The player of New Game carries the combat rifle, so the lift had nothing to take out. Not seen in the game yet.

* **Where it comes from**: the spawn point of New Game (instance 5071) lists pickup 10569 with 20 rounds in it, 20 more (8562) and two other items. The script of the volume around the start (7C34) adds 20 rounds and turns endless ammunition on. Two other spawn points of the level have the pistol.
* **At first it is put away**: either of the lowest two flags of a spawn point (18) does that, and that of New Game has one (0x78A023, 0x66F9E3; a weapon in state 4 cannot be reloaded, 0x750C10).
* **The lift takes it out**: a volume in its cabin (7C2E) and one in front of it (7C38) call `actor` 26 with action 7810 of `logicactionresource_database`. Its name is `Weapon_Draw`. 7C2E turns endless ammunition on again. Both also choose the input map "tutorialsarifattack" (`actorplayer` 49), which is still skipped.

`game/Weapon/WeaponKinds.h` has a table with what belongs to each weapon. For the rifle:

* **Settings** (data 10658): 20 rounds, 0.12 s between shots, 8 damage, a range of 50 m, spread from 1.5 to 16 percent.
* **Fire goes on while the button is held.** That it is automatic is taken from its sound of eight shots, no member of the settings was followed for it.
* **Sound of shots**: sound 87988 is an Assignment with a volume of 0.6 around a Stitching: a wave of eight shots (3047, 0.96 s, repeats) and their end (3048). The end may begin at 0.06 s and every 0.12 s after that, on the sample where the first wave stops. `cdcSound` plays it since the same day ([AUDIO](AUDIO.md)), so as many shots are heard as were fired. Releasing the button, an empty magazine, reloading and putting it away let it go over to its end. Pausing, leaving the level and dying stop it at once, but an end that has begun already plays on for up to 0.8 s. Correction: an earlier version spoke of crossfades of 0.06 s. There are none, the number says how long a place for the end can still be used.
* **Animations** of `weapon_combatrifle_equip` have the same numbers as those of the pistol, without the one for reloading while rounds are left. Reloading takes 3.16 s and has eleven sounds. Correction: 10579, 10581 and 10582 were left out as having unknown conditions. These bytes say that the sound follows bone 2 or 4 (0x605370), so retail always plays them, at frames 0, 58 and 88. Following a bone is missing: everything is heard from the camera.
* **Sounds that are not played**: the animations of both weapons also start sounds that are not in the table, such as 7601, 7629 and 7630 while reloading and 7598 to 7603 and 7626 while taking out and putting away.
* **Flash**: light 10583 and the same three materials as for the pistol, with the sizes and colors of data 10592. Its other five kinds of particles are left out. The end of the barrel was measured on the model.
* **Push** of the camera: data 10584.

The sounds of taking a weapon out and putting it away are now played at the frames of their animations, also if a script does it. Putting the rifle away has no sound of its own.

Missing: changing between two weapons, the secondary weapon of a spawn point, and the state of a weapon that is not the current one.

`actor` 26 (0x830560) performs an action and returns whether it did. Here only `Weapon_Draw` of the player works, with a weapon that is in the table. Any other action is reported and answered with false. Before, the function was missing and stopped both scripts at this call, so what follows it runs now for the first time.

`actorplayer` 43 (0x787AF0) is endless ammunition. Reloading then needs no rounds and takes none (0x750C10, 0x750CB0), but the magazine still has to be reloaded. A checkpoint keeps it, and a new game ends it. The reserve is not shown while it is on.

H takes the weapon out before the ride too. Whether retail forbids that is not known.

### Checks

Windows, MSVC 19.44, RelWithDebInfo, Rust off: the game builds for 64 and 32 bits. All configured tests pass: 49 for 64 bits and 51 for 32 bits, and 45 and 47 with AddressSanitizer. `game_values` has the two script functions. The sound of shots was done afterwards, its checks are in [AUDIO](AUDIO.md). `weapon` has the rate of fire at 30, 60 and 144 pictures per second, `native_checks` the spawn points.

The 32-bit run found a fault in the test of malformed body parts, not in the reader: its table began exactly behind the section, and 32-bit builds take such an address for another resource. The table is now cut in the middle.

Not run: the game itself and `ICARUS_WEAPON_SMOKE` on Windows, and Linux. So nobody has seen the rifle or heard its shots here yet.

## Together with keypads and newspapers (2026-12-31)

This work was written on the branch of the macOS build and then moved to `native-resources`. While the camera is at a keypad the arms are not drawn, and the pistol does not shoot while a keypad or a newspaper is used. Neither was tried in the game. The automatic run now gives the control back to the player, as the opening of Sarif HQ takes it.

Outside of Windows the game gets no mouse buttons yet, so nobody can shoot there. The change for that belongs to the macOS build.

Checked on macOS, merged with the macOS build and that change: 43 of 45 tests pass, the other two were not built. `ICARUS_WEAPON_SMOKE=1` passed in `det_sarifhq_rail_tutorial` and `det_city_sarif`, and so did the six menu modes. The first level looks the same with and without the weapons, by checksum. For this, a missing file (`base_computer.drm`) must not stop the game, as it does outside of Windows.

Not run: Windows, Linux and 32-bit builds. The sections below tell what was checked before the move.

## Bullets make sounds, smoke and sparks where they hit (2026-12-31)

A hit makes a sound, smoke, sparks, splinters or blood, by the surface. `game/Weapon/HitParticles.cpp` moves the particles and knows only numbers. `HitParticlesDraw.cpp` draws them with the materials of the game, there are no new shaders. The layouts are in `game/dtp/hiteffect.h`.

From the installed files, all in `fx_bullet_hit_master.drm`:

* **Sound**: `spg_material.snd` (data 88042) chooses one of eight sounds by the surface. Such sounds are now converted for 64-bit builds. The eight are not in this file, they come with a level, and not all levels have all of them. A missing one is reported and not replaced.
* **Effect**: a `.datfxi` (88064) goes from the surface to one of 15 effects, and each lists some of the 53 kinds of particles in a `.datdfx` (88046).

From the code of retail (0x597520 reads a kind, 0x5933F0 makes the particles):

* Lengths and times are for frames of 1/30 s. The code runs 60 times a second and halves speeds, quarters accelerations and doubles lives.
* Number, life, place, speed, random parts, gravity, spin, and the times of the keys for sizes and colors. Gravity is down in the world, all else is along the wall.
* A kind makes all its particles at once, or some per frame for a while (electrical devices).

Assumed:

* The flags for how a particle faces: to the camera, flat on the wall, or along its path. The files and pictures fit: jets point up, away from the middle of the picture.
* The size is that of a whole side, and stretching is only along the path. Between keys all changes are even.
* The list at +0x208 slows particles down over their life. Smoke that shoots out and stands still fits it.
* People give the sound and the effect of surface 17, flesh, whatever they wear.
* The effect belongs to the pistol. Retail finds it through the weapon.

Missing:

* Surface 0 has a sound but no effect in the file. What retail shows there is not known, here it is nothing.
* Circling around an axis, which two kinds of dust do. Lights and decals of effects, if there are any.
* Particles do not hit anything, and stay where the object was if it moves. Those that objects start follow them, see [GAMEPLAY](GAMEPLAY.md#effects-of-objects).
* The muzzle flash still has its numbers as constants, though its file has the same layout.
* The sounds were only seen to start, without a loudspeaker. Nothing was compared with retail side by side.

### Checks

Tests: `weapon` has the particles, `dtp` their files, `sound` the choice between sounds. On macOS, in a copy as below, 41 of 43 tests pass, the other two were not built.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1` also fails if a material of a particle is missing. It passed in `det_sarifhq_rail_tutorial` and `det_city_sarif`. Its first stage now takes only walls that are wider than the spread, a shot had missed a thin tree. In temporary runs shots at the level were shown as each of 14 surfaces, and pictures of these and of hits on two people were looked at. The six menu modes passed, and the run of the first level, with the same checksum as before.

Not run: Windows, Linux and 32-bit builds.

## Shots push the camera and leave marks (2026-12-31)

`game/Weapon/CameraShakes.cpp` moves the picture after a shot, `game/Weapon/BulletMarks.cpp` keeps up to 128 marks in the level. Both know only numbers. `BulletMarksDraw.cpp` draws the marks with the materials of the game, there are no new shaders.

From the installed files and the code of retail:

* **Push**: `wfx_smallarm_light.camshake` (data 7643). It holds seven curves of 128 samples over 1 s. For the pistol only one is not flat: forward, 10 cm at most. The curves are read as at 0x7719F0 and 0x771A60, in centimeters, along the axes of the camera. Shots that overlap add up. Where the player aims does not change. Shakes can also turn the camera (0x772660, 0x4CFBC0): the turn comes first, and the push goes along the new axes. Several go one after the other (0x771F50).
* **Kind of mark**: a table in the settings of the weapon (+0x6A0) goes from the surface to a picture and a size. The surface is a byte of the collision face (0x761DDE). Surfaces that are not in the table get the entry of surface 0 (0x772960), and some get no mark.
* **Pictures**: a list of materials in GlobalLoading (+0x8).
* **Size and turn** are random, the size from half to the whole.
* **Copy of the picture**: these materials take the color of the wall from what is drawn so far. The pass for them ("Predator") now makes that copy as 0x5453F0 does. Before, they were black. All other materials of that pass get it too.

Assumed:

* The push lasts as long as its file says. The script of the effect could give another time.
* The arms stay where they are while the camera moves, so the pistol comes closer to the eyes.

Missing:

* A mark is a flat square where the bullet hit the collision geometry. Retail cuts it out of the faces that are drawn. So a mark can stick out over an edge, and hangs in the air where the collision is larger than what is seen. This was seen at a tree and in front of a street in `det_city_sarif`.
* Marks on objects and people. They have a table of their own (+0x6A8).
* Of the shakes: changing the angle of the lens, waves, random strength, fading in and with the distance, repeating. A shake that needs one of these is not started.
* Nothing was compared with retail side by side.

### Checks

Tests: `weapon` has the pushes and the marks, `dtp` and `globals` their data. On macOS, in a copy as below, 41 of 43 tests pass, the other two were not built.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1` also fails if the picture of a mark is missing. It passed in `det_sarifhq_rail_tutorial` and `det_city_sarif`. In a temporary run three shots were fired at each of ten surfaces in `det_city_sarif`, and pictures of the marks and of the push were looked at. The six menu modes passed, and the run of the first level, with the same checksum as before.

Not run: Windows, Linux and 32-bit builds.

## The arms move while walking, and shots flash (2026-12-31)

`game/Weapon/ArmsMovement.cpp` mixes the poses for standing, walking, running, sprinting, being in the air and landing. It knows only speeds and times. `game/Weapon/MuzzleFlash.cpp` draws the flash. Both use what the game has, there are no new shaders.

From the installed files:

* **Poses** are complete animations of `weapon_pistol_equip`: walking 60 (1.33 s), running 58 (0.67 s), sprinting 61 (0.53 s), in the air 63, landing 62 (0.4 s). The movement of shooting, reloading and so on is added to them. The eyes bob in them, and the picture follows since 2027-01-01 ([PLAYER](PLAYER.md)).
* **Light** of the flash: `fx_pistol_muzzle_a_light_a` (data 7631), with its color and radius, for the 0.1 s that `muzzle_firstperson` gives. It is read like a light of a level.
* **Particles**: materials 7351, 7659 and 7658 of `fx_pistol_muzzle_a` (data 7663). It has a block of 0x244 bytes for each kind.

Assumed:

* Walking belongs to the speed of a crouched player and running to the normal one, and in between they are mixed. Poses change with a time constant of 0.15 s. Less than 0.2 s in the air counts as a step.
* The arms do not sprint while the hands shoot, reload, draw or holster.
* The meaning of the numbers of the particles: size, first color, 2 x 2 pictures, and a life of 3 frames of 1/30 s. They fit each other and the light, but the code of retail was not read. The numbers are constants here.
* Each particle is one square that faces the camera, turned differently for each shot, and fades to black.
* The flash is at the end of the barrel as measured on the model, as the pistol has no marker.

Missing:

* Smoke, the displaced flame and one particle without a material. There is no particle system.
* The poses for crouching, which hold the right hand at the same place, and for jumping off.
* The first picture of the very first flash is not drawn, probably because its textures are created then.
* Neither the flash nor the movement was compared with retail side by side.

### Checks

Tests: `weapon` has the mixing of the poses, `intro_layout` the light of an effect. On macOS, in a copy as below, 41 of 43 tests pass, the other two were not built.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1` also fails if a part of the flash is missing. It passed in `det_sarifhq_rail_tutorial` and `det_city_sarif`. Pictures of all poses and of three shots in `det_city_sarif` were looked at. In a temporary run the player walked, sprinted and jumped by the code of the game, and the poses followed. The six menu modes and the run of the first level passed.

Not run: Windows, Linux and 32-bit builds.

## The arms and the pistol are seen (2026-12-31)

The arms of the player hold the pistol in front of the camera. It is taken out, shoots, reloads and is put away with the animations of the game. `game/Weapon/WeaponMotion.cpp` decides which movement is shown and knows only times. `game/Weapon/WeaponModel.cpp` makes the poses and draws. `cdcAnim/PoseMatrices.cpp` turns a pose into matrices without an instance. The instance of the player stays hidden.

From the installed files:

* **Arms** are in the model of the player. Its parts have a number (PrimGroup +0x20): 1 is the arms as the player sees them, 2 the body as others do.
* **Pistol**: `weapon_pistol_equip`. Part 0 is the plain pistol. The others are upgrades, silencer, laser and cartridge, and are left out.
* **Animations** are those of this object, 297 of them, made for the bones of the player. Number 86 is the only complete pose for standing. Drawing (89), shooting (91), putting away (93), resting (94) and reloading (95) only hold movement, which is added to it. The pistol has its own for each: 1 to 4, 260 for a slide that stays back, and 296 for reloading while there are rounds left.
* **Hand**: the pose places the pistol where bone 149 of the player is, to a thousandth of a unit.
* **Eyes** are bone 92, at a height of 521.5 in the animations. The camera is higher ([PLAYER](PLAYER.md)), and the arms go with it. The poses for looking straight up and down (874 and 877) turn the pistol around that point.
* **Adding** movement as the sum of the stored rotations, as AnimAdditiveNode does, fits these two poses best: the hands are at most 26 units from a plain turn around the eyes, with the two other orders 61 to 103.

Assumed:

* The arms are fixed to the camera. Retail has poses for looking up and down, and probably blends them.
* The arms are drawn with the field of view of the level.
* It cannot shoot until the animation of drawing has ended, 1.0 s.

Missing:

* Cartridges, magazine on the floor, iron sights and cover.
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
* **Spread** (0x74D450, 0x74F0C0, 0x7522C0, 0x761AA0) grows from 1 to 8 percent of the picture with each shot and comes back. It is measured from the middle to the side of the picture. A bullet falls into one of seven rings, mostly the inner ones.
* **Parts of the body** (0x6661A0): the object of a person lists the segments of each part (base data 0xA0). The global data (0x49C) has a factor for each part, 2.5 for the head and 1 for the others. The person's own (tune data 0x4DC) are added: 5 more for the head of civilians, 100 for that of guards. Headgear can replace the factor of the head.
* Resistances and difficulty apply as for all damage ([HEALTH](HEALTH.md)).

Assumed:

* The new rounds are in the weapon when the animation ends. Retail may add them earlier.
* Part 3 is the head for headgear. Retail looks it up in a table that was not followed.
* A shot stops at the first thing that also stops a look, so glass and thin walls may differ.
* The sound of the empty trigger is that of the revolver, which the files of the pistol name.
* The ids of the data are constants in `WeaponKinds.h`. Retail finds them through the item.

Not from retail:

* The number of rounds in the lower right corner and four lines around the reticle, which show the spread.
* A level that is loaded directly with `--scene` gives the player a pistol and 40 rounds if its spawn point has none. If there is a weapon, it is taken out at once. New Game does neither.
* The console says what each shot hits.

Missing:

* Recoil of the view, bullet holes, blood, pushing bodies.
* Weapons other than the pistol and the combat rifle, upgrades, the silencer, iron sights, and spread from walking and crouching.
* Nobody hears or notices a shot, and nobody shoots back. People keep standing until they fall.
* Sounds have no place in the world, and a sound that is not loaded yet is left out.

### Checks

Tests: `weapon` (rounds, reloading, spread, parts of the body, reading and malformed objects), and more in `dtp_layout` and `global_layout`. On macOS, in a copy without the stop for other systems than Windows: 37 of 43 tests pass and the other six need `windows.h`. `global_layout`, `object_construct` and `level_layout` pass too with stand-ins for four functions of Windows. The archive and queue tests were not run.

In the game, on macOS: `ICARUS_WEAPON_SMOKE=1 ./dxhr --scene det_sarifhq_rail_tutorial` looks for people and presses the button of the mouse through SDL events. A wall stopped the shot at somebody behind it. One person died of a shot at the body (factor 1), another of one at the head (factor 7.5). Then the pistol was emptied into the floor with four reloads. With `ICARUS_SCENE_CAPTURE` it also saves pictures. The level is black there, because its opening story fades out; `det_city_sarif` shows the people, the reticle and the rounds.

It was also tried by hand in `det_city_sarif` on macOS and found to work.

Not run: Windows, Linux and 32-bit builds.
