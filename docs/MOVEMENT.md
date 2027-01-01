# People who move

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
* **Falling** (`cdcAnim/BodyFall.cpp`): the pose freezes and tips over at the feet like a plank, backwards if there is room for 1.8 m, else to another side. Someone who is lower than 0.8 m only freezes. Retail has a ragdoll.

### Missing

* Anyone who decides to walk, except hostile people who lost sight of the player ([ENEMIES](ENEMIES.md)): no routes or schedules. Actor functions 8 and 11 (a waypoint for an NPC) and action 20 with 3 (a way) are skipped.
* People don't avoid each other and walk through closed doors. Meshes of different levels are not joined.
* Running, walking sideways, with a weapon or alert, and turning with the feet.
* People who sit or do something else refuse to walk, which the console says.
* Bodies stay stiff, and don't slide down stairs or slopes. Healing doesn't get anybody up.

### Checks

Tests: `movement` (reading, truncated and 20000 damaged images, ways on 400 random maps against a flood fill, following, falling), and more in `anim_layout`, `level_layout`, `sequencer` and `game_values`. CTest: 45/45 x64 and 47/47 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 42/42 and 44/44. `game/Actor/MovementUpdate.cpp`, which joins this to levels, the floor and the player, was only compiled. Not run: the game, Rust, Linux.
