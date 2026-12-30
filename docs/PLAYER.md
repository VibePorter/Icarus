# Player movement and collision

How the player walks and what stops bodies, lines and sensors. The newest section is first. Test counts are those of the day a section was written.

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
* Assumptions: that 6 m/s is for sprinting, the eyes at 1.6 m and 0.75 m (retail follows a bone), the acceleration, and that floors steeper than 45° (normal below 0.7) do not hold. Who falls out of the level comes back to the last floor after 100 m, which is not from retail either.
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
