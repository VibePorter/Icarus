# Sensors, doors and uber objects

Timed updates, actor sensors, trigger volumes, using objects, and the states of uber objects. The newest section is first. Test counts are those of the day a section was written.

## Breaking objects

Doors, glass, crates and other uber objects take damage and break (2027-01-02, read in retail, not compared and not seen in the game). `cdcObjects/UberObjectState.cpp` has the rules.

* Shots of the player and of enemies reach the section they hit. The resistances of the object (ObjectBaseData + 0x2C) scale the damage first.
* The object (UberObjectProp + 0xB4) and each section (SectionProp + 0x50) have health and a list of stages. A stage can play an animation, enter a state, send an event, change the model, hide or show parts, let people through, or remove the section at once or later.
* Step 0x4B hurts the object and step 0x2C breaks it with a given stage. The level can make an object unbreakable (IntroDataUberObject + 0xC4), and uberobjectbase 9 tells scripts that it cannot be hurt.
* Damage to a whole object sends trigger 0x32 if the player did it, otherwise 0x33.
* Checkpoints keep health, what is broken and what is hidden.

Missing: the pieces that fly off need physics, and effects that start or end with a stage need the effects system; both are reported. A section that should fade out just disappears at the end. Hits by hand (trigger 0x31), damage that depends on the body part, and the noise and messages of breaking are missing. Nothing explodes yet.

Checks: `uber_objects` covers the rules, the data and malformed stages, `intro_layout` the two fields of the level.

## Sounds of objects

Three steps of uber objects start and end sounds (2027-01-01, read in retail). `cdcSound/SoundComponent.cpp` keeps them for each section.

* 0x1C plays a sound of the level, by its resource id. Bit 0 of the second argument makes it follow the object, its upper half says where: 0 is the object, above 0 a segment, below 0 a marker of the model (0x605370, 0x5F0B30). Buttons of elevators, computers and monitors use it, 27 steps in the opening level and 105 in the second.
* 0x1D starts a sound from the list of the object (ObjectBaseData + 0x84), which plays once at a time. If it is ending, the third field of the list says whether the old one is cut (0), ends by itself (1, 2) or keeps the new one from starting (0x5F1320).
* 0x1E ends it, with one of the end types (0x5F0D60).
* When the object goes, what still plays ends with type 4 (0x5F11D0).

Missing: checkpoints do not keep these sounds, other instances than uber objects have none, and a streamed sound stays where it began.

Checks: `sound_layout` covers all of it except where a marker is. In 20 seconds of the opening level four such sounds started, at objects. Nobody has listened to them.

## Timed updates of objects

Objects act through the process function of their family, and everything that moves uses the measured time. The order follows the 32-bit DXHRDC.exe (0x631190).

* GameTracker::seconds is the time of a frame in the game. Scripts, objects, animations and movement all use it. The window clamps it to 0.25 s, automatic runs set it to 1/180 s, for scripts too now.
* Order in spinnycube.cpp: scripts, INSTANCE_ProcessAll, sounds, sensors and trigger volumes, animations, INSTANCE_MoveAll, INSTANCE_AdditionalCollideAll, then poses and collision (cdcWorld/InstanceProcess.cpp).
* ObjectComponent copies the functions of its family from ObjectManager. Init of uber objects and the player is called through them instead of by number. Only uber objects have a process function so far, and no family has an additionalCollide function.
* INSTANCE_PlainDeath removes an instance after all objects were processed. Process functions have to use it instead of ReallyRemoveInstance. New instances act from the next frame on.
* Velocity and acceleration (BallisticComponent) moved objects by 1/60 s each frame, whatever its length. Now they use the measured time. A frame longer than 1/15 s counts as 1/15 s for movement, as in retail, so objects slow down below 15 frames per second.

Gaps:

* Retail processes families in a fixed order, suspends objects that are far away, lets user data replace the functions of its family, and scales time (slow motion). None of this exists here.
* When retail calls the collide function was not found, so it is stored but never called.
* Moving objects do not collide or fall, and m_maxVel is not used. Only the "Yeet" button of the inspector sets a velocity.
* Retail updates trigger volumes before scripts. Here they come after the objects.

tests/process.cpp (new, `object_process`) covers the lookup of functions, order, removal and creation during the update, and movement at different frame rates. Verified on 2026-12-30 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 36/36 x64 and 38/38 Win32. Fourteen memory-related tests, now with object_process, passed under AddressSanitizer (`/EHsc /fsanitize=address /Zi`) on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before.
* Temporary code, removed again, threw an object in the hangar and opened door 6a00 on both widths, with frames of about 10 and 64 ms. The object was within 0.01 units of the calculated place each time. The door ended at the same place and stopped after 0.71 and 0.76 s, a difference of less than one slow frame.
* Not run: the "Yeet" button by hand, Rust, GNU, Linux, and a comparison with retail at run time.

## Actor sensors and trigger volumes

Doors close when the player leaves, and scripts learn who is near. Behavior follows the 32-bit DXHRDC.exe unless noted.

* actorsensor 0 to 8 work (game/script/game/NtActorSensor.cpp). A sensor belongs to the script that has it as a member and calls its gamebase function 60 when the player or an NPC comes near its anchor or leaves. The object that carries a sensor does not block its view, which is an assumption, see SCRIPTS.md. Shapes are spheres, cylinders and half cylinders, which nearly all shipped sensors use. Each sensor looks every second frame.
* triggervolumebase 0 to 9 work (NsTriggerVolume.cpp). The volumes compare the last and the current place of the player, of instances that a script asked for, and on request of all objects made for triggers, and call functions 10 to 15.
* actor 9 returns the controller of the actor, which its script creates ([SCRIPTS](SCRIPTS.md)).
* The box or sphere of a volume is TriggerVolumeExtraData in the intro (object family 0x52). x64 converts it with a check of its size, and the inspector uses the same structure.
* spinnycube.cpp updates both each frame, after the objects were processed. The feet are those of the walking player, or 1.6 m below the flying camera. The object of the player is there too, see PLAYER.md.
* Turning off a sensor while somebody is near leaves its count too high, as in retail.

Gaps:

* Sensors know no bodies, enemies, cloaking or restricted areas. A sensor that only looks for trespassers therefore senses no player, and one that filters by enemies no NPC. The functions about bodies and rays do nothing.
* A sensor with a door width notices NPCs who walk so that their line leads through the door, forwards or backwards, and then until they are out of its range (0x7C9DF0). Before 2026-12-31 it noticed none, so the lab doors stayed shut while people of the first cinematic went through them. Retail also counts those who fight wherever they walk, which is missing, and leaves out those who were just moved to another place; here that is anybody faster than 20 m/s, and since 2027-01-01 those whom a cinematic puts at their first place. In a long frame that could look like a walk, and the door then stayed open while they stood there. From the data of the intro walk this could happen at door 5179. It was not seen in the game.
* Both leaves of a door end their animations before one of them can miss a signal (UberObjectState::Process, 2027-01-01). When somebody left while a lab door was opening, its script closed it as soon as the first leaf was open. The second leaf ended its animation later in the same update, dropped the signal and stayed open until the next person had passed. In the intro walk this happened at two doors just before Koss. tests/uber.cpp covers it, and a replay of the door's data with the times of the walk closes both leaves. How retail orders this is unknown. The first lab door of the walk (5174) is forced open while it is locked, and its lock keeps it from closing; no call that closes it was found in the cinematic. CTest: 48/48 x64 and 50/50 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off), AddressSanitizer 44/44 and 46/46. Not run: the game.
* Lab doors need the script type `clock` to close ([SCRIPTS](SCRIPTS.md)). When the last one leaves, their script starts one with 3 seconds and then sends event 3. Without clocks it stopped before that, so until 2027-01-01 no lab door of the intro walk closed after people. A log of the walk by hand showed this at doors 5177, 5178, 5179 and 517e. Not seen since: doors that close in the game.
* Trigger planes (2027-01-01) call their script when somebody goes through a rectangle (0x623E20), in both directions or in one. The first level has two, 3.0 by 2.5 m and 12.5 by 4.5 m, both one-sided. They were read from the level on both widths, but nobody has walked through one. Planes that move do not notice whom they pass, as in retail. Their objects have no family, so their data is not checked when it is loaded.
* triggervolumebase 17, 19 and 20 and the type for teleported actors are missing.
* Only the original value of a sensor keeps it working. When its script is gone, copies stay valid but sense nobody.
* stickybool 0 is now the only missing native function that the scene runs report. It also came up once for each object that the temporary code below used.

tests/gamevalues.cpp covers shapes, events, counts, copies, scripts that change a sensor during its event, and volumes; tests/intro.cpp the converted data. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* `cmake --build <build-dir> --clean-first` and `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 33/33 x64 and 35/35 Win32, and again after a last change to spinnycube.cpp. Twelve memory-related tests passed under AddressSanitizer on both widths after clean builds. The x64 engine without the Scaleform SDK builds.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before.
* Temporary code, removed again, walked up to 14 usable objects in Sarif HQ and 2 in the hangar, used each and left. Both doors in the hangar and the ordinary doors in Sarif HQ opened, got the event that nobody is near and closed. Some objects stay in their new state (sections in state 6 and 7, and three without a sensor), which was not compared with retail. Both widths logged the same.
* Not run: walking through a door by hand in the window, startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

## Using doors and switches, and more native functions

The player can use uber objects: look at one from close by and press the action key (E). Doors open with their animation. Behavior follows the 32-bit DXHRDC.exe unless noted.

* Trigger 0x13 works. UBEROBJECT_FindTarget (cdcObjects/UberObject.cpp) casts a ray from the camera against the boxes of the sections, checks range, facing side, flags and the script (uberobjectbase 19), and UBEROBJECT_Use runs uberobjectbase 18 and the transition. Reactions now name the user. A box with the name and the key shows at the target, see [UI_PROGRESS](UI_PROGRESS.md).
* The data for this is UberObjectProp::Use, one for the object and one for each section, also converted on x64.
* Sections play the animations of their transitions, and actions 2 (once) and 3 (repeat) work. A section with such animations holds its first frame until then, where it used to repeat it all the time.
* gamebase 41 (is the game being saved or loaded) returns false, because that does not exist here. actorplayer 44 says whether a [briefing](SCRIPTS.md#briefings-2026-12-31) is running. Each door asks for both before it can be used.
* instance 7 to 10 and 17, anchor 0 and 2, modelmarker 0 and 1, playerref 4 and sound 0 to 6, 8 and 10 (game/script/game) work. Sounds follow the anchor they play at.
* music 0, 2 and 3 (NtMusic.cpp) compare, play and stop. A song that already plays in its slot goes on. A missing song is reported.
* cinematic values work, with camera, people, objects, sound and voices ([SCRIPTS](SCRIPTS.md)). A script that waits for one that does not start goes on after five seconds, as in retail.

Gaps:

* Opened doors stayed open at this point. They close since actor sensors work, see above.
* The box that use looks for stays where the closed door was. Objects could be used through walls at this point, see Collision in PLAYER.md.
* Not checked: whether somebody is in the way, whether the player is busy, and the two extra visibility checks of Use. Use + 0x20 lists what the player may be doing without getting a prompt (0x7AF3D0, 77 for keypads and computers). It was mistaken for augmentations that the player needs, so no keypad could be used until 2026-12-31. It is not checked now. Computers can be used since 2027-01-01, see [UI_PROGRESS](UI_PROGRESS.md).
* Transition::input tells apart use (8), drawers and cases (10) and breakable walls (14). All of them use the same key.
* Action 4 is missing. The animations go through the animation graph since then, as in retail, see [ANIMATION](ANIMATION.md).
* Music changes at once instead of fading. music 1 (load for later) is missing, no shipped script that was scanned calls it.
* sound 7 and 9 and the messages at the end of a sound are missing. A modelmarker without an instance does nothing, where retail crashes.

tests/uber.cpp covers use, the conversion of its data, rays and sides, and tests/gamevalues.cpp (new, `game_values`) the value types. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off:

* `ctest --test-dir <build-dir> -j 4 --output-on-failure` passed 31/31 x64 and 33/33 Win32. Twelve memory-related tests, now with game_values and object_construct, passed under AddressSanitizer on both widths after clean builds. The x64 engine without the Scaleform SDK builds.
* The hangar and Sarif HQ ran two cycles on both widths and exited with 0. Both widths draw the same frames. The first and second cycle differ slightly in an animated display.
* Temporary code, removed again, cast rays at each usable section of both levels, used it and logged states and bones over 90 frames on both widths, with the same result in Sarif HQ. Sliding doors open by 436 units, about their width, and stay. Security doors and lids turn. This calls the same functions as the key.
* The temporary program with 250 shipped uber objects accepts all of them under AddressSanitizer and prints the same as before, except for the trigger that no longer counts as missing.
* Not run: pressing the key by hand in the window, listening to music from a script, startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

## States of uber objects

Uber objects (doors, switches, lights and similar) now keep the states of their sections, and scripts can ask for them and send events. Behavior follows the 32-bit DXHRDC.exe.

* cdcObjects/UberObjectState.cpp has the logic without engine dependencies: states, timed, conditional and random transitions, signals, flags, events with their commands, queries, and reactions that call the script. UberObjectHost is what it needs from the engine, and cdcObjects/UberObject.cpp implements it.
* They are processed each frame with the measured time, see Timed updates above.
* Objects send events to linked objects through IntroDataUberObject, whose links are now converted on x64.
* cdcObjects/UberObjectConvert.cpp converts all of UberObjectProp on x64 and replaces the partial converter in ObjectSection.cpp. It refuses arrays that leave their section, except empty ones, which shipped objects have at its very end.
* uberobjectbase 0 (query), 1 (send an event), 2 (an anchor at a section) and 15 (a setting of the level) are in game/script/game/NsUberObjectBase.cpp.
* Actions that work: change the render model (1), remove the section (5), send an event (0xC), broadcast a signal (0x10), show or hide (0x21), set a flag (0x22), send an output (0x37) and change a material (0x3D, see [UI_PROGRESS](UI_PROGRESS.md)).

Gaps. Skipped triggers, commands and actions are reported once per kind on stderr:

* Triggers about the player and characters, game mode, tilting and items are missing. Use by the player came later, see above.
* Commands 8 and 9 and all other actions are missing. Most of these are effects, sounds and interface.
* Since 2027-01-01 objects also make noises (0x2D, 0x2E, [ENEMIES](ENEMIES.md)) and stand in the way of people (0x23, 0x24, [MOVEMENT](MOVEMENT.md)). Action 0 does nothing in retail. 0x5A opens and closes portals for drawing, which Icarus does not use, so it does nothing here.
* 0x09 hides parts of the model, for example the glass of a door that broke (`cdcRender/DrawGroups.h`, 0x60ABD0 and 0x51A1A0, read in retail). Eight steps of objects in the opening level use it. Nobody has seen it in the game yet.
* 0x36 lets sound through the room of a door or shuts it (0x70C4C0), at once or over the time of an animation. Checkpoints keep it. See [AUDIO](AUDIO.md#sound-through-doors).
* 0x3F says whether a section can shine, see below. 0x3D and 0x43 change materials, textures and shader parameters, 0x43 a whole list of the section (SectionProp + 0x164, 0x70A540). 0x52 makes the body of a section anew (0x708C90): here only the obstacle for people moves to where it is now. Sections that physics would move are still reported.
* 0x19 starts an effect, such as water, smoke or sparks. See [Effects of objects](#effects-of-objects).
* Still skipped in the opening level: some parts of effects (see there), hacking (0x2A, 0x46, 0x4C, 0x5B), places where people should not stop in panic (0x32, see [COVER](COVER.md)), the helicopter (0x39), and 0x07 and 0x08, whose purpose is unknown. Its objects do not use 0x3E or 0x40 to 0x42.
* The message table of the object is not used.
* Outputs to objects that are not loaded are lost and reported. Retail delivers them later.
* Limit that retail does not have: 100 nested changes with a transition. For states that lead to each other at once retail has a limit of 10, which is kept.

tests/uber.cpp builds serialized objects and covers the logic and malformed data. tests/intro.cpp covers links, and tests/scriptexec.cpp the script values. Verified on 2026-12-29 with MSVC RelWithDebInfo and Rust off, after clean builds:

* CTest passed 27/27 x64 and 29/29 Win32. The ten memory-related tests passed under AddressSanitizer on both widths.
* The hangar and Sarif HQ ran two cycles on both widths, exited with 0 and drew the same frames as before. Sections enter their initial states there. Level scripts do not start and nobody uses the objects, so no door has been opened in a level yet.
* A temporary program, not in the repo, loaded 250 shipped uber objects under AddressSanitizer and sent each of their 2,174 events. Both widths printed the same states, actions and reactions. This first found the empty arrays above, which the x64 converter had refused.
* The temporary script program, with stand-ins for the two functions, called the same 59,696 shipped functions. 32,567 ran to the end instead of 27,256. All 1,837 queries and 3,871 events had a valid value. Its queries give made-up answers, so this only covers the calls and values.
* Not run: the functions of NsUberObjectBase.cpp from a script in a level, startup without a scene, the interactive menu, Rust, GNU, Linux, and a comparison with retail at run time.

Units and instances start their scripts since then, see SCRIPTS.md. Missing native functions still cause 10,160 stops in the temporary program, most often actor 9, smartscript 2 and 16, instanceref 3 and briefing 2.

## Highlights of objects (2027-01-02)

Objects that can be used now shine when the player looks at them from nearby. Read in retail; nobody has seen it in the game.

* A section shines if its object says so (ObjectBaseData + 0x13C, or its own SectionProp + 0x2EC and 0x2ED), step 0x3F has not switched it off, it can be used now and its script allows that (0x723430). The option ObjectHighlight switches all of it off, and so do cinematics.
* `HIGHLIGHT_Strength` (cdcObjects/Highlight.cpp, 0x7161B0) takes the distance and the angle to the view, with limits from GlobalLoading + 0x70: full up to 1000 units and 5 degrees, none from 5000 units and 25 degrees. ObjectBaseData + 0x13D ignores the angle.
* The object is drawn once more into the light buffer, in a pass of its own after the lights (0x7166A0, order 0x1950), with the strength as shader parameter 0 (0x716750). The editor already marked objects in that buffer. Its post-processing makes the outline.
* Checkpoints keep what step 0x3F set.

Missing: things that the player can only take (0x660190), parts that never shine (ObjectBaseData + 0x140), and the three actions of the player during which retail shows nothing (0x716AB0). Retail asks the script when a state begins, here it is asked while the section would shine. Where rounding takes the cosine above 1 retail has no number and skips the frame, ours goes on.

## Elevators and other moving sections (2026-12-31)

A section can move along an axis (SectionProp + 0xB4). cdcObjects/SectionMotion.cpp has the rule of retail (0x70E7A0): speed up, go on at full speed and slow down in time. Action 0x3A tells it where to go, and trigger 0x27 follows when it arrives. The level can change the way, speed and acceleration (IntroDataUberObject + 0x78). Sections that are attached to a moving one, such as the doors of a cabin, go with it, and so does the player who stands on it. Checkpoints keep all of this.

* The level sends events to an object at its first update (IntroDataUberObject + 0x18, count at + 0x24, 0x4F25E9), once and not again after a checkpoint. That is what locks the call button next to a keypad until the code is accepted.
* Actions 0x50 and 0x51 open and close the outer doors of an elevator (triggers 0x2C and 0x2D), and 0x4D of a button calls it (0x28 down, 0x29 up). The level says which belong together (IntroDataUberObject + 0x2C and + 0x30, converted on x64).
* A section can be attached to another one (+ 0xE8, + 0xEC, 0x707560). A point of its own (+ 0xF8 kind, + 0xFC) then lies on a point of the other (+ 0xF0 kind, + 0xF4): a marker by its id (kind 0) or a segment (kind 1). cdcObjects/SectionPlace.cpp has this. Both points are taken from the animated pose (0x60D5C0), so an animation never moves a part off the point that holds it (AnimComponentV2::HoldSegment).
* Of the 58 shipped sections with motions, those of televisions, two bridges, a scanner and similar move single bones or along another axis. These still send their triggers but stay where they are, and are reported.
* Another deceleration than the acceleration (type 0x41B) is not read. Actions 0x4E and 0x4F, the sounds of elevators, are missing.
* A section with motions takes the whole object along: retail copies the matrices of its segments over those of the object (0x70FD1E). The object isn't drawn, but its script anchors sensors there. If several sections move, the last one wins. Retail also does this for sections with other kinds of movement, which are missing here.
* People and loose objects in an elevator are not carried yet as far as known; only the player was considered.

The elevator to the office of Sarif (`0x507D`) needs the code 0451, which calls it up to the laboratory. A temporary program ran its real data through the state machine, with the answers of its script written by hand: the lower doors close, it goes up for 25.4 s, and the cabin and the upper doors open. It closes again after 3 s if nobody went in. With two people inside it stays below.

Checks (MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled): `uber_objects` covers the motion, its data and changes of the level, `intro_layout` the conversion. CTest 47/47 x64 and 49/49 Win32, AddressSanitizer 43/43 and 45/45. The game was not run for these.

Later the same day the player found the keypad dead, while the button beside it (`0x50F8`) called the elevator without a code. The two causes are above. An automatic run of the opening level with a temporary build then showed that the button starts locked (state 3), the keypad (`0x5097`) is found from the front at all angles tried, its screen opens, and the accepted code unlocks the button, brings the elevator and opens its doors. The digits were not typed there: the program sent the trigger for a right code. Riding was not tried. `uber_objects` and `intro_layout` cover the start events.

2027-01-01: by hand the code opened the elevator, but nothing happened inside. Going in only keeps the doors open. The ride starts with Use at the buttons on the wall of the cabin, which are a section of their own. Sections were all put at the origin of the object, so these buttons lay in a corner of the cabin and the inner doors were in the wrong place. With the attachment above the buttons are 1.26 m above the floor and face the middle of the cabin, and the inner doors close the doorway. The real data in a temporary program: Use at the buttons closes the doors, it goes down for 25.4 s and opens below. `uber_objects` covers the points, rotations and the converted fields. CTest 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled). Not seen in the game. Parts of other objects can have moved as well.

Later that day the player used the buttons at the top: they moved, but the elevator stayed. Its script has two sensors at the doorway, one for anybody within 4.5 m and one for the player on the side of the cabin. They stayed at the bottom while the cabin was at the top, so the script sent event 0x18 (put the cabin where it belongs, without a ride) instead of 0x17 (ride). The console agreed: action 0x4F, which starts a ride, was never reported. Now the sensors follow the cabin as described above. A temporary program with the real data shows both: without a player in the sensor the state goes 11 to 9 and nothing moves, with one it rides down for 25.4 s and opens below. `uber_objects` covers the copy. CTest 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46 (MSVC 19.44, RelWithDebInfo, Ninja, Rust disabled). The ride was not seen in the game. Sensors of other objects with moving sections, such as sliding doors, follow them now too.

The player then rode down by hand. The buttons flew towards the player when used and came back. Their model has a single bone, and in such a model every bone of an animation is that one (0x4659B4, retail too), so pressing them moved the whole panel by 7.8 units (2.5 cm). Our pose wrote this offset into the base matrix of the instance, where it added up with each frame until the ride placed the panel anew. Retail makes the base matrix from the place of the instance for every pose (0x60DCBB). It is now restored after each pose. This applies to everything without a walking system whose animation moves the root. `anim_graphs` has a panel of one bone over ten frames. CTest 48/48 x64 and 50/50 Win32, AddressSanitizer 44/44 and 46/46 (same configuration). With this the player saw it move just a little, which was wrong too: in retail the panel is held by the very bone that moves, so it stays on the wall. Parts that are attached are now held like that. Not seen in the game since. For the root of parts that are not attached retail only applies the change since the last frame (0x4B9CB0, 0x4C08D0), so a fixed pose does not move them. Ours still shows that offset.

## Effects of objects

Step 0x19 starts a `.fxfxa` file at a section, for example the water of a tap (0x58D290). Read in retail on 2027-01-02 and covered by synthetic tests. Nobody has seen it in the game, and nothing was compared with retail.

Correction: the first version (b992a06) started no effect of the real files. They refer to their kinds of particles with a pointer, but the code and its synthetic test expected a plain id. A temporary program, not in the repo, has since read the real effects of a tap and of the exploding door on both widths: particles, lights and the shake are found.

* The file is a list of parts, each with a frame of 1/30 s (0x605950). They have different lengths: two words and as many more as the upper four bits of the first say. The layouts are in `game/dtp/hiteffect.h`.
* A part is a sound at a marker, or something with a type (0x5808C0). Type 3 starts a kind of particles, 21 and 26 end the emitters with an id, 44 removes the particles of a group. The effect that shuts a tap has all three numbers 69, as have the kinds of its water. 24 and 27 belong to effects that do not exist here, and do nothing.
* Kinds name places on the object: where particles come from, whose axes their place and speed have (the world's if none), and what they stay attached to. Water is attached, smoke is not. Kinds whose number of frames is -1 go on until they are ended or the object is gone.
* `UberObjectComposite::UpdateEffects` has the times, `game/ObjectParticles.cpp` looks up the places, and `game/Weapon/HitParticles.cpp` moves the particles as for bullet hits. They are kept apart from those, with the same limits: 1024 particles and 64 emitters. Retail's limits were not read.
* Guess: the gravity of attached particles is in the axes of the object.
* 68 switches on a light for some seconds (0x718570): at most 10 at once, and the oldest one goes for another. Its data is that of a light of a level, followed by its shape and its place on the object (`EffectLight`). `game/EffectLightModel.cpp` draws it, as it does the flash of a weapon. The exploding door of the lab has two, which fade within half a second.
* 72 calls a script as cinematics do (0x773D20). Only `smartfunction_camerashake_start` and `_play` are done, others are reported. The door shakes the camera for 0.3 s by up to 4 degrees, at any distance, as retail gives no position then (0x7C6A30).
* Missing, and reported once: 74 (elevator and helicopter, purpose unknown). Sounds that should be heard everywhere are heard at the object. Hidden objects still emit. Checkpoints do not keep running effects.
* Placed scenery can start particles as it is introduced. Retail dispatches event 1 from the table at object offset 4 (0x616850, 0x605820). Type 0x32 in that table starts the effect by ID through 0x58D290. This was read in retail and checked against the opening level's smoke, sprinkler and spark objects. The scenery pool shares the object particle player and has its own limits of 8,192 particles and 2,048 emitters so scenery cannot exhaust the object pool. Steps that end emitters or remove a group reach both pools, as in retail (0x57FFF0, 0x5904F0); that was added in review and is not covered by a test. Parts other than particle starts in these startup effects are still missing. Some spark objects have no startup command and may need a later trigger.
* For a scene smoke run, set `ICARUS_SCENE_EFFECTS=1` and look for `Scene smoke: scenery particle draw reached` and check for missing effect files or materials. In gameplay, check smoke under doors, sprinkler spray and floor impacts, and the bursts of sparks. Use a tap twice to check that step 0x19 starts and stops water.

Verified with MSVC on Windows using `python tools/research/build.py game` and `python tools/research/build.py tests`. The normal suites passed 52/52 on x64 and 54/54 on x86. AddressSanitizer passed 48/48 on x64 and 50/50 on x86. Synthetic tests include startup event filtering, truncation, emitter movement, and owner teardown.

The DX11 scene smoke test used `ICARUS_SCENE_SMOKE=det_sarifhq_rail_tutorial`, `ICARUS_SCENE_EFFECTS=1`, `ICARUS_SCENE_FRAMES=48` and `ICARUS_SCENE_VIEW=spawn`. Both builds reached particle drawing with roughly 970 live particles and exited successfully after two load and unload cycles with IMF scenery off and again with `ICARUS_SCENE_SCENERY=1`. The Win32 renderer had crashed before scenery quads were batched by material. The only particle diagnostic identified kind 0 in file `6e2f`, a pistol muzzle particle whose shipped data has no material reference. The smoke run checks the draw path. Individual effects still need visual comparison in gameplay.

To see it: use a tap or a drinking fountain, twice. The console names an effect or a file that is not loaded.
