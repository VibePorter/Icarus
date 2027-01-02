# Animation graphs

What is known about the graphs and what runs. The newest section is first.

## Faces that speak

People move their lips, jaw and eyes while they speak. The game uses FaceFX for this: the object has a face, the sound file has the movement. To have a reason to speak, people now also answer when the player looks at them and presses Use without anything else to use.

### Files

Both parts are FaceFX archives, little endian. A string is a 32-bit length and its bytes. An archive starts with `FACE`, a version (0x6C2, also 0x6B8 and 0x6C3 are found), the licensee and project, a table of classes and a table of names. Later parts refer to names by number.

| Part | Where | Content |
|---|---|---|
| Face | ObjectBaseData +0xB8 | Bones with a resting place, and for each a list of shapes that move and turn it. Shapes ("nodes") have a smallest and largest value |
| Speech | Segments of type 2 of a `.mul` stream | For each shape a curve of keys: time, value, slope in and slope out. Times may be negative, so a face can start before the sound |

17,944 streams of the installed game were read. 16,613 have speech for a face, and all but one of these parse. So do all 13 different faces. No person in the 94 levels has a face animation for when they are silent.

### From retail

* Curves are cubic Hermite curves (0xA27630), values stay within the limits of the shape, and all shapes of a bone add up (0x466A80). Positions are multiplied by 3.16 with x negated (0x4665A0).
* Turns of a face bone below 0.86 degrees are none (0x466480), which was missing here. Before that, retail turns the sign of the rotation around. In four people of the opening levels all 1017 rotations of bones and shapes have a negative w, so they turn the short way. See [COMPARE](COMPARE.md).
* The time comes from the sound that is heard (0xA11D60). A face that already speaks does not start again (0x5E8540).
* The FaceFx node (0x46E1E0) lays the face over the pose of the body. Its setting is the length of the fade in frames of 1/30 s, always 10 here. Its other inputs are a weight and a bone set, which leaves the head itself out. So people can look at the player while they speak.
* What people say is in the tune data of their object: a tree of lines for each event, by voice and city, with conditions, weights and shortest times between two lines. The script function controller 30 (0x835860) asks for a line too.

* In a cinematic the face goes over the pose of the file instead, without a fade (0x45EC30). See [SCRIPTS](SCRIPTS.md).

* The same event goes on with the next sound of the line that was begun. At the end the last sound is repeated until the interval of the line is over, then there is a new choice (0x690370, 0x68FAA0). Before, this was assumed for `PlayerInteract` only, and never ended.

### Assumed

* The event of the player talking to somebody is number 277, found by its name `PlayerInteract` in the global database.
* The reach of 250 units, that Use does this only if there is nothing else to use.
* Conditions that ask whether the player has drawn a weapon, is cloaked or unconscious are false. Lines with any other unknown condition are left out, and the condition is reported once.

### Missing

The gestures of conversations, gestures, blinking of silent people, and lines that people say by themselves, as there is no AI. The sizes of the shapes are in the files but not applied.

### Checks

2026-12-31, MSVC RelWithDebInfo, Rust off, clean builds:

* `ctest`: 39/39 x64 and 41/41 Win32. The standalone tests under AddressSanitizer: 36/36 and 38/38. tests/faces.cpp has synthetic faces, speech, streams and lines, also cut off at each byte and with damaged words. tests/anim_graphs.h runs the node.
* `tools/level_runs.py`: all 94 units loaded, unloaded and exited with 0 on both widths, with the same pictures. 82 drew something, as before. Two cycles of the hangar, Sarif HQ and det_city_sarif and eight menu modes passed too.
* Temporary code addressed all 67 people in Sarif HQ, with the same results on both widths: all have a face, 64 have lines, 43 answered and 38 faces moved. The 21 silent ones have only empty lines in the files. Two answers were looked at in pictures: the face follows the sound and comes to rest after it.
* Not run: comparison with retail at run time, pressing Use by hand, a level script that calls actornpc 30.

## Occupations (2026-12-31)

What people do while nothing happens: Megan waits, others talk, write or stand at a window. A level names it in the data of a person (+0x50), as a graph in a section of its own whose animations are all of one `occupation_*` object. These objects are not placed in the level: `objlist.dat` names them among the objects of its unit (a count and object numbers per unit), and `ObjectStreamingCallback` in `stream.cpp` loads all of those with the unit. Without that nobody was animated.

`OccupationData` reads the graph, `AnimOccupationNode` plays it over the usual way to stand, `Occupations.cpp` finds it for a person. Somebody who belongs to a chair, a bench, a railing or a wall names an `anchor_*` object with it. `OCCUPATION_Update` puts them there once the anchor exists, and the occupation begins then. Walking, looking, speaking, cinematics and falling work as before.

### From retail

* The graph and its states, the choice by weight, states that pass on at once, and that the end state is never chosen by itself (0x64F280, 0x650420, 0x650550, 0x650020).
* The place at an anchor is a marker on the model of its section. The section has two marker ids: where a person arrives (+0xE0) and where they are once seated or leaning (+0xE4, 0x651D20). When the level starts retail uses the second one, so nobody walks there (0x7A7F30), and passes over the start state of the graph, which is how they sit down (0x650057).
* People look along the y axis of the marker (0x7A80AB). This agrees with the clips (hands in front at a railing, back behind at a wall) and with how the level turned most of them already.
* A state can have a second animation for the other sex (0x64ED10). The flag is in the tune data of the person at +0x14 (0x650257, 0x77E0B0). It is 1 for Megan and 0 for David Sarif.

### Assumed

* A blend begins when an animation has ended, and takes the frames of the transition.
* With several occupations one is chosen by weight for good. No list of the opening level has more than one. An entry has 0x38 bytes; until 2027-01-01 we read them as 0x20.
* On a route an occupation can begin and end at any time ([MOVEMENT](MOVEMENT.md)). The blend of 0.4 s for that is ours, and so is that an alarm ends it.

### Missing

* Nobody walks to their anchor. Who is moved away from it by a cinematic, script or graph stands in the usual way and does not go back.
* A person more than 30 m from their anchor stays where they are (ours). In the opening level that is `57d3`, which names the chair of `57c0` on another floor.
* Bit 0x10000 of the object number in graphs for anchors is ignored. Its meaning is not known.
* Retail runs occupations through the graph of the person, and ends them when something alarms them.

### Checks

Anchors (2027-01-01): tests/movement.cpp covers the place from a marker, tests/anim_graphs.h who is away, arrived or there already, tests/intro.cpp and tests/uber.cpp the data, also malformed. MSVC 19.44, RelWithDebInfo, Rust off: 48/48 x64 and 50/50 Win32 CTests, 44/44 and 46/46 under AddressSanitizer. A temporary probe converted all 73 people of the opening level: 20 are at an anchor, none malformed. Their places were computed offline: 19 move by 0 to 2.4 m, and the walkable floor ends right in front of the railing and the wall that is cleaned, and behind those who lean. Not seen in the game.

tests/anim_graphs.h covers the graph from serialized data, also malformed, and playing it: blends, weights, both sexes, dead ends, circles, missing animations and walking. tests/intro.cpp covers the data of a person, tests/health.cpp the flag. The seven graphs that people of the opening level use without an anchor were followed offline: all lead on without end, and the first animations of five of their objects (up to eight each) leave the root bone in place. MSVC 19.44, RelWithDebInfo, Rust off: 47/47 x64 and 49/49 Win32 CTests, 43/43 and 45/45 under AddressSanitizer. tests/level.cpp covers the objects that come with a unit. In an automatic x64 New Game run of 50 s all seven objects loaded, people went on from state to state, and Megan and a person near her changed their pose between two pictures.

## Graphs run

Objects and calm characters play what the graph of their object says. Before, objects repeated their first animation, and characters one that was found by a single walk through the graph.

| Kind of object (family) | hangar | Sarif HQ | Sarif city | Now |
|---|---|---|---|---|
| Sections of uber objects (2) | 15 | 173 | 97 | The section says which animation its graph plays. PlayAnimation sends the trigger of the section, 54 in these levels |
| Bodies (0x55) | - | 31 | - | Each lies in the pose that its tune data names, at its own place. All shared one pose beside their place before |
| Simple objects (0x5A) | - | 110 | 4 | 52 take turns between random animations after random times. Those three animations do not move a bone, so nothing is to be seen of it |
| People (0x53) | - | 67 | - | The graph gives the same standing pose and movement as before, bone for bone |
| Without a main graph (0), the player (3) | 1 | 11 | 1 | As before |

A section without an animation keeps the pose of its model, as retail answers that nothing plays. Before, it held or repeated the first animation. An elevator of Sarif HQ was carried off by that, more than 30000 units in ten seconds, and now stays.

What the graphs contain, which set the order of the work:

* Objects need states of type pipeline, fragment and transient, Fragment and DynamicFragment nodes, and conditions on time and of type 0xC.
* The graphs of people have 3078 states with a pipeline, 1080 fragments, 943 transient, 800 state graphs and 133 exits. Their nodes are mostly DynamicFragment 1467, Fragment 1450, DX3RagdollData 908, AutoHosted 647, FaceFx 504, Ragdoll 479, AnimDrivenRagdoll 429, Blend 278, Hosted 225, Mirror 170, ConditionalFragment 162, AdditiveLookAt 154, SmartMovement 99 and OverlayPose 79.
* Their conditions: type 4 3537, type 0 1258, type 3 666, type 6 303, type 7 150, type 5 148, type 2 75, type 0xB 25, type 9 16, type 8 4. Type 1 was not found. About half of the transitions have no trigger. Most blends last 0 or 1 frames, others 2 to 30.

Files: AnimGraphRun makes the nodes and runs them, AnimStateGraph has the states, AnimInterpNode blends, AnimGraphFragmentNode plays what a node names, AnimGraphGame answers for each family. AnimComponentV2 shows the graph while that has a loaded animation, and otherwise what it played before.

### From retail

Addresses are those of the 32-bit DXHRDC.exe.

* Time of graphs is counted in 1/3000 s. Constants in conditions and blends are frames of 1/30 s. A step ends early where an animation or a blend ends, and the rest goes to what follows (0x45E8A0).
* States have six types (0x460E60): 0 pipeline, 1 state graph, 2 transient, 3 exit, 4 fragment, 5 empty. A transient state leads on at once, by a transition without a trigger or by the trigger in its data (0x4645E0). An exit state sends its trigger to the whole graph (0x460580).
* Condition 0 compares the time in the state, 1 the time in the animation, 2 the part of it that has passed in percent (0x465320, 0x4653D0).
* A trigger goes to the outer graph first. Only if that takes no transition does it reach the graph in the current state (0x464CA0). Pipelines pass it to all inputs (0x462190). Triggers that are sent during an update wait for its end, in a list of ten (0x45DED0, 0x45D9A0).
* Transitions without a trigger are tried before each step (0x4650B0).
* A transition has a duration at +0x1C and a start at +0x20: the new state starts at the start minus the duration. +0x14 freezes the old pose, +0x15 the new one (0x4648A1). The blend is linear or follows a curve of the global data (0x4616B0, 0x461820).
* A fragment sends its loop triggers or its end triggers, 16-bit numbers, when it is through (0x46F800). It chooses from a random set at each start (0x46F350, 0x46E6C0).
* A DynamicFragment holds the current pose if +0x28 is 1. Else the game chooses by the slot number at +0x2C: sections of uber objects answer 0xB (0x4EEE40), bodies 0xC (0x6CF020), NPCs 5 and 0xA (0x7440F0).
* A section has its trigger at +4, first animation at +6 (0xFFFF for none) and whether that repeats at +8 and +9 (0x4F4AA7, 0x4EF060).
* Family 0x5A answers condition 0xC from a table in its tune data, by the number at +0x34 of the transition: the state must have lasted for a random time between two limits (0x6E86E0), which is chosen again when the transition is taken (0x6E8460).
* Script native 4 of `instance` sends a trigger, of which 16 bits count, and says whether a transition was taken (0x4D58D0). GameValues now registers it through cdcAnim/AnimTransition.h.

### Assumed or different

* Transient states that lead to each other without an end hang retail. Here the transition is not taken, and it is reported.
* A transient state that leads nowhere for now and an exit state keep the last pose.
* A state that blends into itself, or into one with the same node behind it, freezes the old pose.
* There is no blend from the pose of the model.
* Hosted graphs run once per node that uses them. Retail has one per object.
* An animation that is unloaded gives no pose until its state starts again, also if it is loaded again.
* Random numbers have the same start in each run.

### Missing

* Mirror swaps the sides of the body if its input 1 is set (0x471610), and OverlayPose shows its second pose by the weight in input 3 (0x471ED0). Mostly the game sets these, for walking and cover, and the default is zero (0x4642E0). Nothing sets them here, so both give their first pose. Whether retail leaves them at zero for calm people was not checked.
* The effects of Blend, BlendValue, ConditionalFragment, InstanceHosted and the ragdoll nodes. Each is reported once and passes on its first input, ragdolls the second one. Hosted slot 1 has no graph.
* Curves of blends, and the byte at +0x13 of transitions that keeps the place of the root bone.
* Conditions 5 to 9 of people, and global variables. They are false, as in retail without an answer. Nothing sets the variables of characters, so they stay in their first calm state.
* The sounds that 0x5A plays with a transition. Saving and loading of graphs. The player.

### Checks

tests/anim.cpp and tests/anim_graphs.h cover starts, conditions, triggers, blends, pipelines, the answers for each family, unloading and damaged data; tests/gamevalues.cpp script native 4. Verified on 2026-12-30 together with the equipment and the missions screen, MSVC RelWithDebInfo, Rust off:

* `cmake --build <build-dir>` and `ctest --test-dir <build-dir> -j 5 --output-on-failure` passed 37/37 x64 and 39/39 Win32. The standalone tests with `/fsanitize=address` passed 34/34 x64 and 36/36 Win32.
* The hangar, Sarif HQ and det_city_sarif ran two cycles on both widths, unloaded to no instances and drew the same pictures on both.
* With temporary code, all bones in these three levels were compared between x64 and Win32 at six times of a run of 240 frames at 30 frames per second. None was more than half a unit apart or invalid.
* The same with triggers sent to every graph: 54 was taken by 284 of 285 sections, 36 by all 31 bodies, and a number that no graph knows by none. Both widths gave the same counts.
* The menu modes idle, newgame, exit, back, pause, pause-title, prompt and objectives returned 0 on both widths.
* Not run: play by hand, other levels, Rust, GNU, Linux, and a comparison with retail at run time.

## People look at the player

People turn their head and upper body towards a player who comes near and whom they see, and look ahead again afterwards.

From retail (32-bit DXHRDC.exe):

* The check for a near player (0x642990) uses settings that the data for instances names at +0x6F0: a distance and a chance in percent. They are in behaviorarchetype_database.drm, which is now loaded at startup. The choice is made once each time the player comes near.
* What a person does then is a rule in the global database (+0x6C and +0x70): which parts of the body look, for how long and how quickly. "PlayerNear" uses the head and the upper body and has no end. The rule and its speeds become variables of the animation graph (0x672BD0).
* Pipelines have a default for each input (+0x18): the number of a variable, or a constant if that is 0.
* The AdditiveLookAt node (0x7663F0) has two angles from -1 to 1, each with a controller (0x822CC0) that turns the bone towards the target with a highest speed. It adds up to four of eight animations by these angles (0x766130). The axes of the bone are turned around first, as bones look along -y (0x828320). It keeps still if the target is too close, and does not turn further than its animations go.
* Which bones it moves is a bone set of the object. Retail builds these when the object is loaded, from ranges of bones in the base data at +0xA0 (0x5A5758). ObjectSection does the same on both widths.

Assumed or different:

* Retail asks its system for senses whether the player is seen. Here the player has to be in the half in front of the person, with nothing in between.
* The target is the camera. Retail adds a height from the data of the player to its position.
* A bone set that the object does not have counts as all bones.
* There is one target at a time.

Missing:

* The other rules: talking, scripts, scenes, and PlayerNearSpecial for a state of the player that is not known.
* Settings that the data of an intro replaces (at +0x38), and forced angles, turned bones and bone sets in variables. No person in the levels below needs the last three.
* Eyes do not move on their own.

Checks on 2026-12-30, MSVC RelWithDebInfo, Rust off:

* `ctest --test-dir <build-dir>`: 37/37 on x64, 39/39 on Win32. Under AddressSanitizer 34/34 and 36/36. tests/anim.cpp, anim_graphs.h, globals.cpp and object.cpp cover the angles, weights, chances, rules, defaults of inputs, bone sets and malformed data.
* Eight menu modes and two cycles of the hangar, Sarif HQ and det_city_sarif ended with exit code 0 and without instances left, with the same pictures on both widths.
* Temporary code put the camera next to three people in Sarif HQ. They turned to it, with the same angles and pictures on both widths, and the pictures were looked at. Two were also tried from behind and did not react. The first version turned heads away from the player, which only the pictures showed.
* Not run: walking up to people by hand, a close look in other levels, Rust, GNU, Linux, and a comparison with retail at run time.

## Standing characters move

Standing NPCs breathe and shift a little. Before, they were statues: the animation used was the pose that standing starts with, which has one frame.

* The idle animation is at +0x9C of the movement set (+0x9C the list, +0xA0 the number), which the planner returns for an idle request (0x7441C5, 0x740B50). +0x8C/+0x90 is only the start (0x73FB00).
* It mostly holds movement only (AnimFragment::mHasSubtractedFrame). cdcAnim/AnimNodes/AnimAdditiveNode.cpp plays the start pose, gives bones that it does not mention their place in the model, and adds the movement. For a civilian of det_city_sarif that is 1 frame plus 175 frames, 12 seconds.
* The offset of the root bone moved the instance in every frame, so people slid across the floor, about 200 units in six seconds. For NPCs it is now part of the pose only (AnimComponentV2::BuildSegTransforms). In the builds of 2027-01-01 before this was corrected, a fix for objects brought the same back for people, so Megan turned around while she stood. Retail moves characters with the walking system. Ours is in [MOVEMENT](MOVEMENT.md). Objects are as before.

Assumed or left out: rotations are added as stored, which is exact only for small ones, and how retail combines them was not read. All characters with one animation move in step. Heads turn towards the player since then, see below. So do faces, see the top. Gestures do not move.

tests/anim.cpp covers the two animations of a set, the fallbacks and adding one fragment to another. Verified on 2026-12-30, MSVC RelWithDebInfo, Rust off: 37/37 x64 and 39/39 Win32 CTests, 21/21 under AddressSanitizer on both widths, the scene and menu runs. With temporary code in a copy of the tree (x64), characters in det_city_sarif kept their place over 200 frames while their joints moved, and pictures at several times were looked at. The second Sarif HQ picture of x64 differed from Win32 in two full check runs and matched in eight runs on their own; why is not known. Not compared with retail.

## Choosing what an NPC plays

cdcAnim/AnimGraph.cpp walks the graph of an NPC to the animation that it starts with. It follows states, pipelines, embedded graphs, AutoHosted, Hosted, Fragment and SmartMovement nodes, and answers three kinds of condition. The other nodes are passed through by their first input, which is reported. Objects are not affected.

All NPCs of dlc_hangar, det_city_sarif, det_city_police and det_sarif_industries, 535 with all scenarios started, now stand. People stood in the bind pose before, arms out: they have no animations of their own, so they had no animation component. The Box Guard robots were folded low.

Where the animation of a person comes from:

* The files of their objects depend on a library (animation\animlibs\human, human_civilian, human_combatant_npc). Base data +0xC4 refers by id to a list in it: a pointer and a count at +4. The game installs it as the second list of animations of the object (0x5A5CA0). References to animations say which list they mean.
* The graph reaches Hosted nodes. Each asks the game for a hosted graph with a slot number (event 0x3E9, 0x6593D8). The data for instances (base data +0xBC, instance +0x4C) maps slots to hosted graphs: a count at +0x480 and pairs at +0x484. Slot 1 is filled by the game as it runs and is reported.
* The graph ends in the walking system: a SmartMovement node (0x76B0B0) mixes seven DynamicFragment inputs, which the game fills. The weight of the seventh is zero unless a move is being made (0x76A8E0, 0x73EBA0).
* What the planner starts with comes from the movement sets of the same data: a count at +0x53C and sets of 0xC0 bytes. Each has three criteria (+0x40, +0x4C, +0x58: fits anything, or a list of values). Every criterion doubles the score if it fits anything and multiplies it by four if it names the value, the highest score wins (0x73F3D0). +0x90 of the set points to the number of the animation, and +0x8C says which list it is in (0x73FB00).

What is asked, and what answers it here:

| Question | Answer | Why |
|---|---|---|
| Movement mode, criterion +0x40 (0x77E420) | 0, and 3 for running to cover | The pointer is null until the movement system first runs |
| Weapon in use, criterion +0x4C (0x73F310) | 0 | NPCs hold nothing here |
| AI state, criterion +0x58 and condition 0xB (0x7857B0, 0x83EF90) | 0 | There is no AI. Retail starts some in state 2 or 9 (0x637FD0), which is not read |
| Animation variables 0x68 and 0x19, conditions 3 and 4 (0x46549E, 0x4654E1) | unset, so 0 | Nothing walks or acts here (0x45D770) |

Civilians and most others get animation 292 of their library, armed characters 453 or 728, the Box Guards 4 of their own list.

A bone that an animation does not mention now stays where the model has it (AnimPose::KeepBindOffsets, only for NPCs). Without this it fell onto its parent, which tore the faces of people apart. Retail was not read for this.

Assumed or left out:

* NPCs hold no weapons, so armed ones may stand differently from retail.
* Walking, triggers and blending came later, see above.
* The pictures were looked at, but not compared with retail at run time.

tests/anim.cpp covers the movement data, slot table and library in both layouts with malformed input, the scoring, the conditions and the walk on graphs built in memory. tests/object.cpp checks the size of the graph references on 64-bit. Verified on 2026-12-30, MSVC RelWithDebInfo, Rust off:

* 37/37 x64 and 39/39 Win32 CTests, 21/21 under AddressSanitizer on both widths. The hangar, Sarif HQ and menu runs passed on both widths. The Sarif HQ pictures changed, the same on both widths, as its people are posed now.
* Temporary code in a copy of the tree started all scenarios of the four levels and counted the NPCs on both widths, with the same counts. Pictures of people in det_city_sarif and det_sarif_industries were looked at on x64. No scenario starts by itself in the levels tried, so how many of these NPCs normal play shows was not checked.
* An earlier Win32 build of this day crashed with heap corruption when the hangar was unloaded, while another session was editing the tree. It did not happen again. The cause is not proven.
* Not run: other levels, longer play, Rust, GNU, Linux.

## How retail runs a graph

The facts below are read from the 32-bit DXHRDC.exe and checked against the graphs of the objects in dlc_hangar. The addresses are those of the code.

Structure:

* A state graph has states of six types: pipeline, state graph, transient, exit, fragment and empty (0x460E60). The field that our header calls primaryOutputIndex is the state that it starts in (0x461003).
* A pipeline is a set of nodes and wires. Nodes can embed another pipeline or state graph. Their data is that graph.
* Each node type registers a factory at startup, for example Fragment (0x46E8E0) and AutoHosted (0x7672B0).
* Settings of nodes are offsets into the `ext` block of the graph that is running, so objects that share a graph can differ (0x45DA90).
* An AutoHosted node runs one of the hosted graphs of the object. Its number is a byte in that block (0x45F390).
* A Fragment node reads a pair of 16-bit numbers from it: mode 0 is an entry of the animation list of the object, 1 of its second list, 2 a weighted random set (0x46E620, 0x46E6C0).

Transitions:

* On activation and later, a transition is taken if its trigger number matches, it is enabled and one of its condition groups holds. A group holds if all its conditions do (0x4653D0). Trigger 0 means no trigger.
* A condition has 20 bytes: a type, a byte that negates it, and parameters.
* The engine evaluates types 0 to 4. Every other type goes to a function that the game sets on the animation component, and is false without one (0x4655A4).
* Two such functions were found: 0x6E87B0, which knows type 0xC only, and 0x78AC80, which asks another object. A search for constants cannot find one that is stored from a register.

Type 0xB is answered by the script object of the instance: 0x782B40 for actors, 0x78B2D0 for others. It calls a script with the arguments of the condition.

A state graph that starts in a transient state takes the first transition without a trigger whose condition holds.

Triggers, blending and more nodes are described in the section at the top. The effects of most pipeline nodes were not read.
