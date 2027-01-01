# Player movement and collision

How the player walks and what stops bodies, lines and sensors. The newest section is first. Test counts are those of the day a section was written.

## Standing eyes as high as the player's head (2027-01-01)

Seen in the game: with the eyes at 521.5 the player looked at the lips or nose of Megan, but should be taller. They are now at 591 (1.87 m) while standing. Crouched they stay at 252.85 (0.80 m), since the crouched body ends at 278.

Measured in the installed files, skeletons at rest: the eyes of the player's own head are at 591, those of Megan at about 555, her bone 92 at 553. The standing body of the player ends at 629. In the walk with Megan (`cut_01_shq0_walktalk_intro`) the camera is 537 to 571 above the floor in the frames looked at.

**Assumed: that the standing camera belongs at 591.** The code and animation 222 give 521.5 above the origin of the player, and no addition was found in the code. So either something that raises it is still missing, or retail is lower than this. A picture of retail next to Megan would settle it.

* The bobbing is as before, measured from the calm height of the bone (`WeaponModel.cpp`), and added to the new height. The arms and the weapon go up with the eyes.
* Other people look from 553, Megan's height taken for all, and no longer from the height of the player.
* Shots of enemies can hit the player up to 629, before up to 1.8 m. They aim at 75 % of the height of the eyes, so higher as well.

Tests: `collide` has the new height. The new height was not seen in the game.

## Height of the eyes, and their bobbing (2027-01-01)

The standing height of the camera in this section is out of date, see above. The heights of the bone are right.

`game/Weapon/EyeMovement.cpp` moves the picture as the eyes move in the animations of the player. It knows only numbers. `WeaponModel.cpp` makes the poses, without a weapon as well.

Read in the code: in first person, retail puts the camera at a bone of the player, with its place and rotation and without smoothing (`CameraMode_Combat`, 0x6A2D60; `SmartVariable_BoneTransformation`, 0x828320). The object of the player gives the segment at 0x1E8.

Measured in the installed files: it is segment 154, which has the id 92, the eye bone that the arms use already.

| | Animations | Height of the eyes | Up and down |
|---|---|---|---|
| Standing | 222 | 521.5 (1.65 m, was 1.6 m) | none |
| Crouched | 233 | 252.85 (0.80 m, was 0.75 m) | none |
| Walking, without a weapon / pistol / rifle | 224 / 60 / 60 | 517 / 521 / 522 | 11 / 1.3 / 1 |
| Running | 223 / 58 / 58 | 520 / 520 / 522 | 3.3 / 3.1 / 1.7, without a weapon also 19 forward and back |
| Sprinting | 225 / 61 / 61 | 530 / 496 / 521.5 | 0 / 4.9 / 0 |
| Landing | 229 / 62 / 62 | 517 / 517 / 519 | 13 / 13 / 8 |

The first numbers are animations of the object of the player, the others of the equipped weapon. The eyes also turn, by about a degree at most while moving and by 2 degrees while the rifle is reloaded. So the bobbing of retail is small, and there is no number for its strength.

* Only the picture moves. Walking, aiming, what enemies see and checkpoints keep to the calm position. While running the crosshair can be off by up to a third of a degree.
* The arms now stay with the body, so they no longer bob in place of the eyes.
* Not in cinematics, in front of a screen, or while flying.

Assumed: which animation belongs to which state (by their lengths and how they look in numbers), that the turn of the eyes comes after looking up or down, and that the eyes take about 0.1 s to follow when other animations take over. How walking and running are mixed is that of the arms ([WEAPONS](WEAPONS.md)). The pistol is held 15 units higher while walking crouched, which is left out.

Tests: `weapon` has the bone, the view and the change between animations, `collide` the heights. Not compared with retail, and not seen in the game.

## Character, hull and moving object collision (2026-12-30)

Instance collision now places the upright body of NPCs separately from their visible model shapes. Robot parts can stop movement, and corpses stop it only when their intro says so. Convex hulls are built from the geometry of the currently loaded object file. Lines and floor hits report the instance and model segment they hit. The walker remembers its supporting segment and follows its translation and rotation; it can crouch when a moving object leaves insufficient headroom. The geometry solver remains our own approximation of retail's contact solver.

The hull decoder accepts the box, disc and wrap nodes observed in the available data. Discs use 24 synthetic corners; this is an approximation, not retail geometry. Bad, missing and unloaded geometry yields no hull. Hull faces are read from the current file when instance shapes are placed, so a reused hull address does not retain geometry from an unloaded file. Floor hits keep an owner per gathered triangle or capsule. Collision remains single-threaded and its gathered buffers are shared. Object bodies are updated when `COLLISION_InstancesMoved()` is called.

`tests/collisionworld.cpp` uses synthetic files and moving instances to check people, robots, corpses, malformed hulls, unload/reload, changed geometry, hit ownership, lifts, rotating platforms, doors and presses. `tests/collide.cpp` also checks convex hull construction, overlap and walking. The x64 native converter and Win32 serialized layout were exercised by `object_construct`.

Verified with MSVC 19.44.35229, RelWithDebInfo, Ninja, Rust disabled:

* `cmake -S tests -B build-collision -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo`; `cmake --build build-collision`; `ctest --test-dir build-collision -j 4 --output-on-failure`: 35/35 x64.
* From the x86 developer prompt, with `$buildX86` set to a short directory outside this long worktree: `cmake -S tests -B $buildX86 -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo`; `cmake --build $buildX86`; `ctest --test-dir $buildX86 -j 4 --output-on-failure`: 37/37 Win32. The first x86 build directory inside the worktree failed because an MSVC object path exceeded its limit; the shorter directory worked.
* For each architecture, with `$engineBuild` set to a short build directory: `cmake -S . -B $engineBuild -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DICARUS_TESTS=OFF -DICARUS_RUST=OFF`; `cmake --build $engineBuild --target dxhr`: both linked.
* In both widths, `ICARUS_AUDIO=miniaudio ICARUS_SCENE_CYCLES=1 dxhr.exe --scene <unit>` exited with 0 for `dlc_cargo_sas_hangar` and `det_sarifhq_rail_tutorial`. The paired frame checksums were `8eecee4fd9d9009d` and `59f98446b3e6ba06`. After each unload, the scene had zero instances. Automatic scene runs do not walk and do not draw Sarif HQ's static scenery.
* With `/EHsc /fsanitize=address /Zi` for C++, `/fsanitize=address /Zi` for C and `/DEBUG /INCREMENTAL:NO` for linking, `ctest -R '^(collision|collision_world|object_construct)$' --output-on-failure` passed 3/3 on x64 and 3/3 on Win32.

After merging it with the newer animation and script work, on the same day (MSVC, RelWithDebInfo, Rust off):

* The complete tree: 38/38 on x64 and 40/40 on Win32, 35/35 and 37/37 under AddressSanitizer.
* Two cycles of the hangar, Sarif HQ and det_city_sarif and eight menu modes ended with exit code 0 on both widths, without instances left and with the same pictures as before.
* Temporary code let a walker go straight at each of the 67 people in Sarif HQ from four sides. The level was in the way 138 times. All other 130 ways ended in front of the person, and without the body all of them led through. Both widths gave the same numbers. The other two levels have no people in automatic runs, and none of the three has a convex hull.

Not verified: playing by hand against these changes in the installed levels, convex hulls and moving platforms in a real level, retail comparison at run time, non-MSVC builds and Switch. Dynamic objects still have no general physics or process functions. Collision of objects without a drawn model and per-mesh level settings are still missing.

## The object of the player

The object of the player is where the player walks, so scripts that ask for its place get the right one, and there is only one of it per level.

* Retail creates the player at one spawn point (0x630223): the intro that `UnitData::startIntro` (0x150) names, or the first one of player.drm when that is -1. Only this intro gets the model of the player. We gave it to all of them, so Sarif HQ had five players, the engine used the last one, far from the start, and sensors took the others for NPCs.
* In the 726 units of the installed game that could be read, the value is -1 or the index of a player intro. 25 units name one of several, and 19 have several without naming one.
* spinnycube.cpp places the object each frame before scripts run (`G2Instance_Place`), at the feet and turned like the camera. The flying camera takes it along, like it did for sensors before.
* The object is hidden, because the camera is inside its head. This also keeps it out of the way of lines and use. Automatic runs leave it visible at its spawn point.
* Trigger volumes no longer report the player as one of the others too.

With temporary code, removed again: in Sarif HQ (both widths) and the hangar (x64) the object had the place and direction of the camera while standing, walking, flying and after a jump to another place.

Gaps:

* Retail picks a random player model when the starting intro has none. Here such a level has no player.
* The body can't be seen, in mirrors or as a shadow either.

tests/level.cpp covers levels with two spawn points, and tests/gamevalues.cpp the trigger volumes.

Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* 35/35 x64 and 37/37 Win32 with `ctest --test-dir <build-dir> -j 4 --output-on-failure`. The clean builds had stopped at movie_startup_checks, which another agent was editing and did not link, and were completed a minute later. Thirteen tests passed under AddressSanitizer on both widths after clean builds.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. Both widths draw the same frames. The hangar draws the same as before. Sarif HQ has four instances less (2635), and a comparison with the old way of creating players shows that only the pixels of a second Jensen in front of the start have changed.
* Not run: scripts that ask for the place of the player, checked by what they do; startup without a scene, Rust, GNU, Linux, and a comparison with retail at run time.

## Walking

The player walks: gravity, stairs, slopes, crouching and jumping. W/A/S/D walk, Space jumps, C crouches and stands up, left Shift sprints, and N changes between walking and the flying camera, which goes through everything.

* cdcCollide/Walk.cpp moves the player, without engine dependencies. The body floats above the feet, so what is lower is a step. A line straight down finds the floor. `COLLISION_Floor` and `COLLISION_Fits` are new for it.
* From retail: both bodies (object of the player at 0x78C and 0x790: radius 0.3 m, 1.66 m high and 0.33 m above the feet, crouched 0.61 m and 0.27 m), the speeds at 0x64, 0x74 and 0x78 (2.5 m/s crouched, 5 m/s, and 6 m/s in another mode, 0x77E440), gravity (0xAA69B8, 16.3 m/s²) and the height of jumps without augmentation (1.1 m, GlobalPlayerInfo 0xC80, 0x7BC0D0). In the file of GlobalPlayerInfo, that structure starts at 0x150 of section 0x15533.
* Assumptions: that 6 m/s is for sprinting, the acceleration, and that floors steeper than 45° (normal below 0.7) do not hold. Who falls out of the level comes back to the last floor after 100 m, which is not from retail either.
* Sensors and trigger volumes get the real feet.

Found on the way, and corrected:

* A body that did not fit moved through walls. This let walkers leave Sarif HQ from the top of a cabinet, and may be the drop of 2000 units that was seen before. Now its middle never gets through a wall.
* With the mouse free, each camera movement made new ImGui windows for all intro buttons, which took 2 ms more per frame for good, 200 ms after a few seconds. Their names no longer depend on the camera.

With temporary code, removed again: 48 walkers per level walked for 25 seconds each in the hangar and Sarif HQ, some of them sprinting, jumping or crouching. None left the level, and both widths ended at the same places. A frame of walking takes 0.13 to 0.17 ms in the hangar and 0.4 to 0.5 ms in Sarif HQ, 11 ms at worst. The interactive loop ran in Sarif HQ (x64) and the hangar (Win32) with simulated movement, a jump and crouching.

Gaps:

* There are no animations, footsteps, fall damage, ladders, cover, slow walking (left Ctrl) or jump augmentation.
* Tried by hand later that day and found good. Other levels were not tried.

tests/collide.cpp covers speeds and jumps at several frame rates, stairs, slopes, low passages, gaps, lifts, closing doors and random walks in a closed room.

Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* Clean builds, then `ctest --test-dir <build-dir> -j 4 --output-on-failure`: 34/35 x64 and 36/37 Win32. Only movie_startup failed (tests/movie_startup.cpp line 176), while the UI movie player was being edited by another agent. Thirteen tests, with collision, passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. Both widths draw the same frames, and the same ones as before walking (these runs do not walk, and show no scenery, see SCENE_RUNS.md).
* Not run: startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

## Collision

The player collides with levels and objects, and lines of sight stop at walls. Behavior follows the 32-bit DXHRDC.exe unless noted.

* cdcCollide/Collide.cpp has the geometry, without engine dependencies: lines against the collision meshes of levels and against the boxes, spheres and capsules of objects, and moving an upright capsule that slides along what it touches. Lines follow retail. Moving is our own code, as retail has a general contact solver.
* cdcWorld/CollisionWorld.cpp asks everything that is loaded. It is used for walking (see above), for using objects, and for sensors shaped like cones and beams.
* Meshes are placed relative to the origin of their level, `Level::origin` at 0x40. Retail moves a loaded level by the difference to that vector (0x4B6E20). The files have no scale.

The origin was compared with drawn terrain in 30 files of the installed game, 11 of them levels with collision meshes. For 7 of those, 6% to 43% of sampled drawn vertices have a collision surface within 8 units above or below, and none without the origin, with twice the size, or with the opposite origin. Two levels had too little drawn terrain, det_sam__background draws nothing where its collision is, and det_fema_masterunit took too long to compare.

With temporary code, removed again, in Sarif HQ and the hangar on both widths:

* There is a floor below 13 of 14 and 3 of 4 places in front of usable objects, at the height of the bottom of the doors. The other place in the hangar is outside of the level. The one in Sarif HQ was not explained.
* 24 bodies walked about for ten seconds each. None left the hangar. In Sarif HQ one fell by 2000 units, see Walking, and one started inside of an object, which lets it move freely.
* Closed doors stop a body, and the ones that open (5073, 5079, 6a00) let it through. 5076 to 5078 go to state 7 when used and their leaves never move, so they still stop it. Whether retail opens them is unknown.
* A line takes 0.004 to 0.05 ms and a move about 0.1 ms, 2.4 ms at worst.

Gaps:

* Shapes of characters, convex hulls, turned meshes (none in files) and collision of objects without a drawn model are missing. Retail lets scripts and streaming change single level meshes.

tests/collide.cpp covers lines, trees, gathering, moving and the origin; tests/level.cpp the converted meshes. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 35/35 x64 and 37/37 Win32. Thirteen tests, now with collision, passed under AddressSanitizer on both widths after clean builds.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. Both widths draw the same frames.
* Not run: walking about by hand in the window, startup without a scene, the interactive menu, the build without the Scaleform SDK, Rust, GNU, Linux, and a comparison with retail at run time.
