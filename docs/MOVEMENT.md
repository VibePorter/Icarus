# People who move

## Articulated falling (2027-01-01)

Death and knockout now start `cdcAnim/Ragdoll.cpp` from the last animated world pose. Each model segment becomes a joint; fixed time steps apply gravity and the initial fall direction, constrain each parent link to its original length, and keep joints above the floor at the person's feet. Bone matrices follow the solved links, so the torso and limbs can settle separately. A person already below 0.8 m keeps its pose. The old `BodyFall` remains as a testable reference but is no longer used for people.

**Read from retail:** `AnimRagdollNode` creates a `RagdollComponent` at 0x4736E0 through 0x511910, using 1–24 authored rigid bodies with 0x84-byte records. At 0x473F90 it reads those bodies to build the animation pose. `DX3AnimRagdollDataNode` at 0x76B500 selects a rig from actor state. The shipped actor graphs contain Ragdoll, AnimDrivenRagdoll and DX3RagdollData nodes. None of the rig's numerical constraints are decoded in Icarus yet.

**Our approximation, not compared with retail:** the gravity, damping, joint distances, directional push and floor contact above. It uses every model segment instead of the authored rigid bodies. It has no decoded per-actor rig, joint angle limits, body shape or world collision. Joints may overlap and bodies do not slide down stairs. It does not claim to match retail poses or timing. It keeps the existing death and knockout entry point and the current animation when a body begins to fall. See [COMPARE](COMPARE.md) for what a meaningful retail comparison requires.

**Checks:** `movement` with a synthetic branching skeleton, lengths, articulated movement, floor contact, a lying body and a bad hierarchy. MSVC 19.44, RelWithDebInfo, Rust off: `python tools/research/build.py tests` passed 50/50 x64 and 52/52 Win32 tests, and 46/46 and 48/48 under AddressSanitizer. Focused `movement|anim` checks passed again after the final change. `python tools/research/build.py game` built x64 and Win32. An installed `det_sarifhq_rail_tutorial` 200-frame x64 scene smoke loaded, drew and unloaded with exit 0; it reported the already missing `pc-w\\base_computer.drm`. The smoke did not kill a person, so the fall is **not yet seen in the game**. Try Kill on a person in the Instance window and watch that the torso and limbs settle, without sinking below the floor or remaining stiff. No console line currently marks the fall; `Movement:` lines report missing navigation meshes or blocked movement, not the physics update.

## They walk, turn and fall over (2026-12-31)

People (family 0x53) can find a way through a level, walk it, turn on the spot, and fall over when they die or are knocked out. Nothing sends them anywhere yet except buttons in the Instance window ("Walk to me", "Turn to me", "Stop") and one step of sequencer graphs that turns a person to the player. None of it was tried in the game.

### The navigation mesh

`Level` 0x20 and 0x24 point to the start of a NavPower image and to its end. `cdcCollide/NavMesh.cpp` reads it. From the start, which has a word before the image:

* Image: version 2 at 4, size at 8 (from 0x18 on), number of graphs at 0x2C, graphs from 0x30.
* Graph: version 0x1C, layer at 4, bytes of areas at 8, of everything at 0xC, radius at 0x18. Areas start at 0x13C, a tree follows, which is not used.
* Area: centre at 0x10, number of edges in the low 7 bits of 0x28, edges from 0x34. An edge has the offset of the neighbour in the graph (0 for none) and a corner.

There is a graph for each size of body. Layer 1 is for people (radius 95). Some levels don't have it; then the one with the smallest radius is taken.

Checked on the 76 installed levels that have a mesh, with the reader itself: all are read, with up to 1801 areas in a graph. For 4560 random pairs of areas there were 3071 ways. Every point that was checked on them is on the floor of the mesh, and a search took 0.05 ms on average and 0.35 ms at most (x64, /O2). The pairs without a way were not looked into; meshes have parts that are not connected.

### What is from retail

* The data above, and the walking animations of a movement set (0x68 kind, 0x6C count, 0x70 list; 0x740250, 0x73EBF0): several with a weight, or one for each of six directions, of which the first is straight on.
* The speed is that of the root bone in the animation (`AnimFragment_Speed`). It agrees with an independent decoder on all 442 clips that were compared, 206 of which move. In the models of all 70 installed people that were looked at, bone 1, the root of these clips, is the first one.
* Action 20 of graphs with 0 (0x6DA860): its data points to a flag for the player and the index of an instance. That it turns the body (0x78D270) is an interpretation.

### What is ours

* The search (A*, then pulling the way tight). Retail uses the NavPower library.
* `PathFollower`: people turn at 3.5 radians per second, and stop walking to turn if the way is more than 1 radian to the side. Retail has animations for starting, stopping and turning.
* The change between standing and walking takes 0.25 s. Retail mixes seven animations in its SmartMovement node.
* People wait while the player is within 0.9 m ahead of them. Their height is that of the floor under them.
* A cinematic, script or graph that moves a person, or an animation other than standing, ends their way.
* **Falling:** the direction is chosen backwards if there is room for 1.8 m, else to another side. `cdcAnim/Ragdoll.cpp` animates the joints from their current pose as described above.

### Missing

* Anyone who decides to walk, except hostile people who lost sight of the player ([ENEMIES](ENEMIES.md)): no routes or schedules. Actor functions 8 and 11 (a waypoint for an NPC) and action 20 with 3 (a way) are skipped.
* People don't avoid each other and walk through closed doors. Meshes of different levels are not joined.
* Running, walking sideways, with a weapon or alert, and turning with the feet.
* People who sit or do something else refuse to walk, which the console says.
* Bodies have no collision with walls or steps and don't slide down stairs or slopes. Healing doesn't get anybody up.

### Checks

Tests: `movement` (reading, truncated and 20000 damaged images, ways on 400 random maps against a flood fill, following, falling), and more in `anim_layout`, `level_layout`, `sequencer` and `game_values`. CTest: 45/45 x64 and 47/47 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 42/42 and 44/44. `game/Actor/MovementUpdate.cpp`, which joins this to levels, the floor and the player, was only compiled. Not run: the game, Rust, Linux.
