# Animation graphs

What is known about the graphs and what runs. The newest section is first.

## Standing characters move

Standing NPCs breathe and shift a little. Before, they were statues: the animation used was the pose that standing starts with, which has one frame.

* The idle animation is at +0x9C of the movement set (+0x9C the list, +0xA0 the number), which the planner returns for an idle request (0x7441C5, 0x740B50). +0x8C/+0x90 is only the start (0x73FB00).
* It mostly holds movement only (AnimFragment::mHasSubtractedFrame). cdcAnim/AnimNodes/AnimAdditiveNode.cpp plays the start pose, gives bones that it does not mention their place in the model, and adds the movement. For a civilian of det_city_sarif that is 1 frame plus 175 frames, 12 seconds.
* The offset of the root bone moved the instance in every frame, so people slid across the floor, about 200 units in six seconds. For NPCs it is now part of the pose only (AnimComponentV2::BuildSegTransforms). Retail moves characters with the walking system, which does not exist here. Objects are as before.

Assumed or left out: rotations are added as stored, which is exact only for small ones, and how retail combines them was not read. All characters with one animation move in step. Heads do not turn towards anyone: that is the AdditiveLookAt nodes, whose target the AI chooses. Faces (FaceFxNode) and gestures do not move.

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
| Movement mode, criterion +0x40 (0x77E420) | 0 | The pointer is null until the movement system first runs |
| Weapon in use, criterion +0x4C (0x73F310) | 0 | NPCs hold nothing here |
| AI state, criterion +0x58 and condition 0xB (0x7857B0, 0x83EF90) | 0 | There is no AI. Retail starts some in state 2 or 9 (0x637FD0), which is not read |
| Animation variables 0x68 and 0x19, conditions 3 and 4 (0x46549E, 0x4654E1) | unset, so 0 | Nothing walks or acts here (0x45D770) |

Civilians and most others get animation 292 of their library, armed characters 453 or 728, the Box Guards 4 of their own list.

A bone that an animation does not mention now stays where the model has it (AnimComponentV2::KeepBindOffsets, only for NPCs). Without this it fell onto its parent, which tore the faces of people apart. Retail was not read for this.

Assumed or left out:

* NPCs hold no weapons, so armed ones may stand differently from retail.
* Blending, triggers and walking do not exist.
* The pictures were looked at, but not compared with retail at run time.

tests/anim.cpp covers the movement data, slot table and library in both layouts with malformed input, the scoring, the conditions and the walk on graphs built in memory. tests/object.cpp checks the size of the graph references on 64-bit. Verified on 2026-12-30, MSVC RelWithDebInfo, Rust off:

* 37/37 x64 and 39/39 Win32 CTests, 21/21 under AddressSanitizer on both widths. The hangar, Sarif HQ and menu runs passed on both widths. The Sarif HQ pictures changed, the same on both widths, as its people are posed now.
* Temporary code in a copy of the tree started all scenarios of the four levels and counted the NPCs on both widths, with the same counts. Pictures of people in det_city_sarif and det_sarif_industries were looked at on x64. No scenario starts by itself in the levels tried, so how many of these NPCs normal play shows was not checked.
* An earlier Win32 build of this day crashed with heap corruption when the hangar was unloaded, while another session was editing the tree. It did not happen again. The cause is not proven.
* Not run: other levels, longer play, Rust, GNU, Linux.

## How retail runs a graph

The facts below are read from the 32-bit DXHRDC.exe and checked against the graphs of the objects in dlc_hangar. The addresses are those of the code.

Structure:

* A state graph has states of six types: pipeline, state graph, transient state, a fifth type that is not identified, fragment and empty (0x460E60). The field that our header calls primaryOutputIndex is the state that it starts in (0x461003).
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

Not read: blending between states, the pipeline nodes other than the ones above, and triggers.
