# People who move

The current restoration sequence and completion gates are in [RAGDOLL_PLAN](RAGDOLL_PLAN.md).

## Articulated falling (2027-01-01)

**Read from retail, applied to Icarus:** `0x510300` sums pose translations along an endpoint bone's ancestry without applying each bone's rotation. `0x5112A0` adds the authored endpoint offset to that sum before sending it to the body builder. Icarus now transforms both endpoint offsets with the character root basis when initializing body centers; the previous code used each endpoint bone's basis. Using the root basis for the shared transform is an approximation until that builder's transform inputs are decoded and compared.

**Read from retail, not yet implemented:** `0x4733F0` copies a position and orientation from every physics body into 0x30-byte animation-node records. `0x4730A0` walks the model hierarchy and uses those records to write pose corrections. This confirms that body orientation is part of retail's fall and pose reconstruction; simply aligning each bone with a parent-center link cannot reproduce it. The joint API calls at `0x5107B0` also set angular limits for joint kinds 1 and 2, and use distinct constructors for kinds 3 and 4. Their physics and world-contact responses remain to be decoded.

The constructor calls in `0x5107B0` are `0x4FFB30` (kind 1), `0x500890` (kind 2), `0x508BC0` (kind 3) and `0x5006F0` (kind 4). Each eventually calls `0x4FEFF0`. Those functions and the world step are the next code path to decode before replacing the approximate distance constraints. No builds or retail runtime captures are required for that investigation.

In the kind-1 constructor `0x4FFB30`, the pivot and the two frame directions are stored separately in each body's local coordinates by applying the inverse body orientation. The parent's pivot first subtracts its world position, as does the child's. For a missing parent body, the constructor keeps a world-space frame instead. The current Icarus solver has only a distance between body centers, so it cannot enforce those authored pivot frames.

The kind-2 constructor `0x500890` likewise stores local pivot and two local axes for each body, then forms a third axis by their cross product. Kind 3 (`0x508BC0`) constructs perpendicular directions around its supplied axis and transforms a full frame into each body's local coordinates. Kind 4 (`0x5006F0`) stores only the pivot in both body frames. Thus even the joint with no angular limit still constrains two rotating anchor points, not the two body centers. The physics step and the pose reconstruction details remain to be inspected.

**Read from retail's world update:** `MultibodyClient::vf7` (`0x4C7EF0`) advances the physics world through `0x50FE20` and `0x50FD50`. The latter performs broadphase and terrain work (`0x499030`, `0x498740`) before stepping connected islands in `0x511BE0`. That function gathers bodies, joints and contacts for each island and sends them into `0x512FC0` or a job path. Terrain contact generation in `0x498740` produces multiple contact points per body. This confirms that the present per-body floor clamp and six parent-distance passes differ from retail at the update level as well as the joint level. The island solver and contact material response have not been decoded yet.

`0x512FC0` allocates per-island body and constraint arrays, calls `0x5122C0`, `0x512650` and `0x512D00` in that order, then accumulates the solved linear and angular values back into each body. This is the concrete update chain to follow for the physics step. The current Icarus `1/120` fixed Verlet step is independent of it and should not be treated as a retail constant.

`0x5122C0` asks each joint (`0x509410`) and contact (`0x4FA450`) to emit constraint rows. `0x512650` computes each row's effective mass from inverse body mass, inertia and the linear/angular Jacobian, and includes the step duration in its bias. `0x512D00` runs projected Gauss-Seidel over those rows: compute bias minus the Jacobian times both body velocities and an accumulated-impulse term, scale by effective mass, add to the prior impulse, clamp to the row's lower and upper bounds, then apply the impulse difference to both bodies' linear and angular velocities. This is an impulse solver, so replacing Icarus's position-only projection needs body velocities, orientations and inertia as well as local joint frames.

`cdcAnim/RagdollImpulse.h` now implements the row-iteration kernel, effective-mass calculation, rotating-anchor, contact-normal and angular-axis Jacobian rows, quaternion vector rotation, and free position/orientation integration from `0x4F92F0` and `0x4F9240` as pure functions, with synthetic checks in `tests/movement.cpp`. It is not yet connected to `Ragdoll::Apply`: angular limit state, body mass and inertia, contact generation against world geometry, and pose reconstruction must be implemented first. The functions and tests have not been built under the current no-build instruction.

`0x509410` dispatches constraint-row generation by a joint type byte at +0x178. The ragdoll constructors select type 5 for kinds 1 and 4 (`0x509050`), type 8 for kind 2 (`0x504BF0`) and type 0x13 for kind 3 (`0x507180`). The four authored kinds therefore feed three row generators. This narrows the next decoder work to those generators and their shared helper `0x501CC0`; the contact row generator is `0x4FA450`.

`0x509050` emits three translational rows from the difference between the two rotated anchor points. If the joint has more than three rows (kind 1), it then emits angular rows through `0x501CC0`; kind 4 ends after the three anchor rows. The setup stores opposite linear Jacobians and angular terms from the rotated anchor arms. The angular limits in `0x501CC0` remain to be decoded before enforcing hinge motion.

After the island solve, `0x513480` applies accumulated impulses to linear and angular velocity and calls `0x4F92F0` to integrate each body. `0x4F92F0` advances position from linear velocity and orientation through `0x4F9240`. The latter computes `q + (dt/2 * angularVelocity) * q` and normalizes it. `0x4F92F0` also asks each attached collision shape to correct the resulting transform, with up to four attempts before it resets velocities. The orientation update and quaternion vector rotation (`0x4CECB0`) are now isolated in `RagdollImpulse.h`; shape-based correction is still missing.

`0x4CF610` converts the row-basis bone matrix to a quaternion. Its trace and largest-diagonal branches are now in `RagdollQuaternionFromRows`, to initialize independently rotating bodies from the animated pose. This helper is not connected to the active fall yet.

`0x512AF0` applies separate linear and angular damping factors `clamp(1 - coefficient * dt, 0, 1)` before constructing constraint rows. `DampRagdollBody` now implements that calculation in isolation. The authored or variant source of the two per-body coefficients still needs to be connected.

For mass properties, `0x5107B0` scales the shape-derived matrix through `0x4C4A50` and passes it to `0x4F88C0`. That function validates the mass properties, stores mass at body +0x14C, sets inverse mass at +0x150, and inverts the inertia matrix through `0x4F8730`. `0x512AF0` rotates that inverse-inertia matrix into world space before constraint preparation. The shape-derived matrix and body-local frame still need to be decoded to supply `PrepareRagdollImpulseRow` with retail values.

Death and knockout start `cdcAnim/Ragdoll.cpp` from the last animated world pose. For people with a decoded rig, only the authored rigid bodies become simulated joints; other model segments follow their nearest simulated ancestor. Fixed time steps apply gravity and the initial fall direction, constrain each parent link to its original length, and keep simulated joints above the floor at the person's feet. A person already below 0.8 m keeps its pose. The old `BodyFall` remains as a testable reference but is no longer used for people.

**Read from retail and installed data:** `AnimRagdollNode` creates a `RagdollComponent` at 0x4736E0 through 0x511910, using 1–24 authored rigid bodies with 0x84-byte records. At 0x473F90 it reads those bodies to build the animation pose. `DX3AnimRagdollDataNode` at 0x76B500 chooses a variant from actor state. The character's `.dat` resource has a count at +0x5C and a pointer at +0x60 to 0x5C-byte variants. Each variant has a body count at +0x38 and a pointer at +0x34; each body names its model bone at +4, optional endpoint bones at +6 and +0x14, endpoint offsets at +8 and +0x18, and a parent body at +0x24 (0x5112A0). The record also has mass at +0x28, radius at +0x2C, shape kind at +0x30 (0 capsule, otherwise box), second box dimension at +0x34, joint kind at +0x40 (0 root, 1 hinge, 2 two axes, 3 cone, 4 free), joint pivot at +0x44, two axes at +0x50 and +0x5C, angular values at +0x68..+0x78 and a still unnamed axis parameter at +0x7C. `0x5107B0` constructs the shapes and joints. The variant scales mass at +4 and dimensions at +0xC. `cdcResource/CharacterData.cpp` now reads these fields into owned data. The sample `male_white_a` has five variants of 16, 16, 15, 6 and 11 bodies.

**Read from retail, not yet compared:** the nine 4-byte-spaced choices at tune data +0x3A4 are selected in `0x76B500`. A knocked-out actor uses choice 2; the ordinary death path uses choice 4. When at least choice 5 ragdolls are active, it uses choice 6, or choice 8 when at least choice 7 are active; a word of -1 disables that choice. Other branches depend on actor and scene state. Retail clamps the chosen index to the last variant. Six sampled characters have choices 0, 2, 0, 1, 0, 4, 4, 5, 3. Icarus now uses the health and active-count choices, but does not implement the scene-specific branches. Its active count is the number of Icarus `Ragdoll` objects, which may differ from retail's physics components.

**Read from retail:** `AnimRagdollNode::vf5` at 0x4736E0 also changes limits and per-axis parameters after body creation and ramps some of them over time. That behavior depends on settings supplied by the graph as well as the rig record. The current Icarus fall has no equivalent phase; reading static limit fields alone cannot reproduce it.

The parser retains the as-yet unnamed body values at +0x38, +0x3C and +0x80. The first two feed body setup in 0x5112A0; that function does not read +0x80. Naming or applying them requires following the physics calls further.

**Our approximation, not compared with retail:** the authored endpoint bones and offsets now place the initial body centers; body masses weight link corrections and authored dimensions determine floor clearance. The solver still calculates gravity, damping, joint distances, directional push and floor contact itself. Its endpoint transform and contact handling have not been compared with retail. The pivot and axes are decoded but not used. It does not enforce the authored angular limits or joint types, simulate independent body rotations, collide with other bodies or use world collision. Bones may overlap and bodies do not slide down stairs. It does not claim to match retail poses or timing. See [COMPARE](COMPARE.md) for the comparison boundary.

**Checks before the latest edits:** Synthetic `health` tests read two variants and reject invalid counts, parents, bone IDs and offsets; `movement` checked a mapped rig, an unsimulated child, lengths and floor contact. The full standalone suite passed 50/50 x64, 52/52 Win32, 46/46 x64 AddressSanitizer and 48/48 Win32 AddressSanitizer tests. Both game builds completed. The clean x64 game loaded, drew and unloaded `det_sarifhq_rail_tutorial`. A previous temporary x64 probe started a fall on person `5022`: from frame 30 to 180, bone 1 moved from (15298, 32215, 54773) to (15285, 32234, 54436), and bone 12 from (15301, 32201, 54828) to (15327, 32272, 54436). The current shape, mass, selection and trace edits have **not** been built or run at the user's request. No visual inspection or retail runtime comparison has been done. For a later check, set `ICARUS_RAGDOLL_TRACE` to a private CSV path and use Kill or Knockout on a person. Each row has instance ID, chosen variant, elapsed seconds, body center and the corresponding model bone matrix. No console line marks the fall; `Movement:` lines concern navigation and blocked movement.

An attempted focused build on 2027-01-01 was stopped when the user requested no builds until the ragdoll is fully restored to retail behavior. It produced no test results. The endpoint-offset change above and its synthetic regression test remain unverified.

## They walk, turn and fall over (2026-12-31)

People (family 0x53) can find a way through a level, walk it, turn on the spot, and fall over when they die or are knocked out. They walk the routes of their level, and buttons in the Instance window send them too ("Walk to me", "Turn to me", "Stop"). Walking routes was traced in the game, but nobody has looked at any of it.

### The navigation mesh

`Level` 0x20 and 0x24 point to the start of a NavPower image and to its end. `cdcCollide/NavMesh.cpp` reads it. From the start, which has a word before the image:

* Image: version 2 at 4, size at 8 (from 0x18 on), number of graphs at 0x2C, graphs from 0x30.
* Graph: version 0x1C, layer at 4, bytes of areas at 8, of everything at 0xC, radius at 0x18. Areas start at 0x13C, a tree follows, which is not used.
* Area: centre at 0x10, number of edges in the low 7 bits of 0x28, edges from 0x34. An edge has the offset of the neighbour in the graph (0 for none) and a corner.

There is a graph for each size of body. Layer 1 is for people (radius 95). Some levels don't have it; then the one with the smallest radius is taken.

Checked on the 76 installed levels that have a mesh, with the reader itself: all are read, with up to 1801 areas in a graph. For 4560 random pairs of areas there were 3071 ways. Every point that was checked on them is on the floor of the mesh, and a search took 0.05 ms on average and 0.35 ms at most (x64, /O2). The pairs without a way were not looked into; meshes have parts that are not connected.

### Routes

Retail calls them waypoint sets. A level has a table of them in its ADMD block: the number at 0x6C, the sets at 0x70, 0x60 bytes each with nodes of 0x50 bytes. `cdcWorld/WaypointConvert.cpp` reads them, `game/Actor/Patrol.cpp` has the rules and `game/Actor/PatrolUpdate.cpp` the people. The opening level has 43 sets with up to 10 nodes.

* People get one from their own data (kind 0 at 0x54, which used to be called unknown), from action 4 of sequencer graphs, or from functions 7, 8 and 11 of `actornpc`. Action 4 was taken for animations of people before. That was wrong.
* Everybody has four places for routes (0x6BAA60): calm, calmed down, and two for alarmed people. Without one for their state they use the first.
* A set is a loop (0), one way (1, ends at the last node) or goes back and forth (2). A node that nobody can reach is left out (0x78D3F0). Without a first node people start at the nearest one (0x714F60).
* At a node they can stand for a time, look somewhere or do an occupation, also on a chair (0x798020).
* Conversations, cinematics and seeing the player interrupt a route, and people go on with it afterwards. Checkpoints keep it.

The console says who gets a route, and who has no way to a node ("Patrol: person ...").

Missing: alarmed people only remember their routes. All ways to move other than walking, what people say at a node, and whether somebody else has the chair already. In a list with several occupations the next one does not start when the time of one is over.

### Obstacles (2027-01-01)

Steps 0x23 and 0x24 of uber objects put something in the way of people and remove it. Locked and broken doors do that; ordinary closed doors remove it. `NavObstacle::Make` has the rule of retail for the box (0x709C40: a scale from the middle and an offset). `NavMesh::Without` cuts the box out of the areas, with the distance that the mesh keeps from walls. How it cuts is ours, retail leaves it to NavPower.

* The box is that of the model. Retail takes the collision, so chairs of cinematics, whose model is a dot, hardly stand in the way here.
* A way that was found before an obstacle appeared stays.
* The opening level has 28 on both widths, the same ones. Its mesh goes from 881 to 934 areas, and all links still go both ways. All eleven people on routes still got theirs.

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

* Anyone who decides to walk by themselves, except on routes and hostile people who lost sight of the player ([ENEMIES](ENEMIES.md)). Action 20 with 3 (a way) is skipped.
* People don't avoid each other, and walk through closed doors that are not locked. Meshes of different levels are not joined.
* Running, walking sideways, with a weapon or alert, and turning with the feet.
* People who sit or do something else refuse to walk, which the console says.
* Bodies have no collision with walls or steps and don't slide down stairs or slopes. Healing doesn't get anybody up.

### Checks

Tests: `movement` (reading, truncated and 20000 damaged images, ways on 400 random maps against a flood fill, following, falling), and more in `anim_layout`, `level_layout`, `sequencer` and `game_values`. CTest: 45/45 x64 and 47/47 Win32 (MSVC 19.44, RelWithDebInfo, Ninja, Rust off). AddressSanitizer: 42/42 and 44/44. `game/Actor/MovementUpdate.cpp`, which joins this to levels, the floor and the player, was only compiled. Not run: the game, Rust, Linux.

Routes came later, on 2027-01-01, with more in `level_layout`, `intro_layout`, `movement`, `sequencer` and `game_values`. CTest: 50/50 x64 and 52/52 Win32, AddressSanitizer 46/46 and 48/48, and the game builds on both widths (same setup). `PATROL_Next`, `PATROL_Nearest` and `PATROL_Facing` were compared with retail ([COMPARE](COMPARE.md)); what people do at a node was only read. In 20 seconds of the opening level (`ICARUS_MENU_SMOKE=first-level`, both widths, a temporary trace on x64) 11 people took a route from the start: 10 reached their node and did what it says, and the last was still walking 37 m through the building. All those routes have one node, so going on to the next one was not seen. Not run: routes from scripts and graphs, Rust, Linux, macOS.

### Inertia continuation (2027-01-01)

Read, not compared: checked 0x4F8730 and caller 0x4F88C0 with lookup and disassembly. The symmetric inverse uses the lower triangle and rejects determinants below the float at 0xA8DAE8 (1e-5). Added `InvertRagdollInertia` with transactional output and explicit nonfinite rejection at the portable boundary. Added synthetic diagonal, singular and negative-determinant checks; none were run. This helper is not connected to the active solver. Shape mass properties, world inertia rotation, angular limits, contacts and pose reconstruction remain open. No build, test execution or game run was performed under the existing user constraint.

### Shape inertia and damping continuation (2027-01-01)

Read, not compared: followed 0x5107B0 into 0x50A440 (box) and 0x50A570 (capsule). Added `RagdollShapeInertia`, preserving the 0.2 minimum dimension ratio, box full extents, capsule cylinder/hemisphere mass split and the authored transverse-inertia constants. Constants were read from the local executable. `RotateRagdollInertia` supplies the tensor rotation independently of engine matrix storage. These helpers remain disconnected from the active fall.

Read: 0x511910 copies variant +0x20 and +0x24 into setup fields; 0x510070 copies setup into component +0x1380. 0x5107B0 passes component +0x13A0 to 0x4F8A00 (body +0x158, angular damping), and +0x139C to 0x4F89E0 (body +0x154, linear damping). The parser now preserves these two variant fields and rejects nonfinite values. This closes their data-source question; applying them awaits solver integration.

Added synthetic box, sphere-limit capsule, invalid mass, transactional output and identity tensor-rotation checks. No build, test execution, comparison emulator or game run was performed. `git diff --check` passed. Full retail restoration is still open, including body-frame construction, joint limit preparation and graph ramps, collision manifold generation/material response, active solver integration and animation-local pose reconstruction. Existing Verlet behavior remains active.

### Angular preparation and timestep continuation (2027-01-01)

Read, not compared: traced 0x501CC0 with disassembly, its settings setters 0x4FD890/0x4FD990/0x4FDA30/0x4FDA60 and the state preparation in 0x507930. Added `RagdollLimitStop` and `RagdollAngularTerms`: equality activates the lower/upper stop, motors retain symmetric bounds in the interior, limits select unilateral bounds, predictive motor travel shifts activation boundaries, and a motor directed back from a stop contributes explicit opposing body torques. These are row-preparation terms, not yet active angular constraints. Force bounds use the retail maximum finite float constants at 0xA8B180/0xA95A7C. The torque result must be applied before external acceleration is calculated.

Read: 0x512650 prepares `(target - error * reduction) / dt - J * (velocity / dt + externalAcceleration)`; 0x512D00 solves against a zeroed acceleration-change array. 0x513480 applies forces and torques with dt at velocity writeback. Added `PrepareRagdollRowBias` and `ApplyRagdollSolvedAcceleration` to keep these units explicit. Existing direct kernel fixtures do not establish the units or integration of the active simulation.

Added synthetic limit equality, both unilateral stops, motor torque, predictive activation and timestep bias/writeback checks. Replaced the previous continuation's `assert` checks with this suite's always-enabled `CHECK` macro, which also removes their missing-header dependency. No builds, test execution, game runs or emulator comparisons were performed. `git diff --check` passes. Active solver integration, full joint coordinate evaluation (including cone), graph-dependent changes, shape/world manifolds, contact materials, shape correction and pose reconstruction remain unfinished. The active fall is still Verlet; retail behavior is not restored.

### Terrain response continuation (2027-01-01)

Read, not compared: followed 0x498740 -> 0x497CD0 -> 0x48EC90/0x48EAF0 into capsule/triangle 0x493410 and box/triangle 0x492880. Terrain gathers up to 32 candidate points per body, groups similar normals (0x496DC0, dot product strictly above the double constant 0.949999988079071), and reduces a group to at most five points before 0x4FABD0 prepares its material response. Candidate face flags select enabled edge tests. The current portable triangle type loses those edge flags and surface IDs; it cannot yet supply equivalent manifolds or materials.

Implemented the static-world row branch of 0x4FA450 as `BuildRagdollTerrainRows`, including the tangent construction of 0x50EA40, per-point unilateral normal rows, penetration allowance, thresholded restitution, centroid tangent rows and multi-point torsional friction. Tangential force budget is explicitly a prepared force, not an arbitrary Coulomb coefficient. The 0x4FABD0 force budget and sliding-friction force path remain to be implemented; this row helper is disconnected from the active fall. The collision geometry stage and moving-body contact branch remain open. Added synthetic two-point normal/tangent/torsional rows, disabled tangents, no friction, empty manifold and insufficient output checks. No build or test execution was performed.

### Terrain geometry continuation (2027-01-01)

Implemented, not built or compared: `CollideTriangle` now owns the source face flags and surface ID; `CollideGather` preserves them. Existing aggregate-created triangles default to enabled edge bits. `COLLISION_BodyGeometry` exposes owned movement geometry and source instance/segment IDs, excludes the falling actor through the supplied query, and rejects invalid bounds. It uses Icarus's existing scene gathering; transformed terrain meshes and dynamic-body response are still unsupported there. Synthetic boxes/hulls still have default surface IDs rather than decoded physics materials.

Read 0x493410, 0x4932E0, 0x493BF0 and 0x4955A0, including capsule output signs and the sphere signed-plane/absolute-distance branch in disassembly. Added `CollideCapsuleSegmentContacts` for capsule/triangle face and enabled-edge contacts, with degenerate segments routed to a sphere-region calculation. It preserves retail's small triangle expansion constants, strict face-interior tests, two-point cap, edge-mask tests, closest-segment threshold, and the distinction between capsule surface points and sphere triangle points. The sphere region calculation is expressed with barycentric closest-region tests; equivalence at floating-point boundaries is unverified. A source review corrected two-sided sphere depth to absolute plane distance and its strict plane-tangency rejection. Degenerate triangles and nonfinite inputs are explicitly rejected at the portable boundary.

`RagdollContacts.h` now groups a maximum of 32 candidate contacts by the first normal with dot product above the retail threshold and reduces each group to its tangent extremes plus deepest point, retaining source order and deduplicating selected indices (0x496DC0 / 0x498740). Point weights are reciprocal retained counts. Added synthetic capsule face, backface, degenerate sphere, signed sphere depth, tangent equality, edge eligibility, output capacity, metadata preservation, owned world snapshots, exclusion and manifold reduction checks. None were run. `git diff --check` passes. These geometry and manifold stages are not yet connected to `Ragdoll::Apply`; box/triangle clipping, material preparation, full joint coordinate evaluation and graph ramps, active island integration and pose reconstruction remain open. No build, test execution, comparison emulator or game run occurred.

### Planned restoration: phase 1 started (2027-01-01)

Created `docs/RAGDOLL_PLAN.md` with explicit dependencies and acceptance gates through active integration and verification. Additional audit found the world-level adaptive step policy in 0x4C7EF0: threshold 1.1538461446762085, maximum update 2, quiet-mode recovery after 90 time units, two equal half steps in slow mode, and persistent-force preservation on the first half step. Disassembly confirms the second call reloads the already-halved stack argument. Added `PrepareRagdollSteps` with an explicit retail-time-unit contract; the caller time conversion remains open, so this is not connected to the active fall.

Read: raw body mass is multiplied by variant mass scale and 0.009999999776482582 in 0x5112A0. Shape inertia is independently multiplied by the variant +0x2C setup value through 0x5107B0/0x4C4A50. The parser now preserves this separate `inertiaScale` instead of losing it. 0x4F90F0 starts new bodies at identity, and 0x510100 subsequently sets animation-derived body positions and orientations; shape and body frames must therefore be audited separately before initialization is connected.

Added timing fixtures for normal updates, clamped slow updates, force retention, exact recovery boundary, threshold equality and invalid negative time, plus a parser fixture for independent inertia scale. No build, test execution or game run. Static whitespace check passes. The plan's first audit is in progress, not complete; active behavior remains unchanged by these additions.

### Phase 1: caller time and initial translation velocity

Read, not compared: retail frame update 0x631190 converts measured seconds through double 30.0, stores a float, clamps it to 2, and calls MultibodyClient slot 7 at 0x631458. Added `PrepareRagdollStepsFromSeconds` to preserve this contract. The world-level policy is still disconnected from the active fall.

0x510360 averages endpoint bone translation velocities from the current and previous animated matrix arrays, dividing by measured seconds times 30. Added `RagdollInitialLinearVelocity`; missing history gives zero. The active path still lacks animation-history retention and still uses its approximate push. Angular initialization 0x510440 and the shape/body transforms remain under investigation. Added synthetic unit-conversion and velocity fixtures; none were run. See the phase-1 progress entry in [RAGDOLL_PLAN](RAGDOLL_PLAN.md).

### Phase 1: angular initialization

Read, not compared: implemented both branches of 0x510440 in `RagdollInitialize.h` after checking argument order, cross-product direction and division in disassembly. Distinct endpoint bones use the center-relative endpoint motion over seconds-times-30; same-bone initialization uses current quaternion times inverse previous quaternion and converts it to a shortest rotation vector without timestep division. The zero-vector threshold comes from 0x4CD420. Synthetic fixtures were authored but unrun. Animation history, body/shape transform setup and connection to the active ragdoll remain open; the active Verlet fall has not changed.

### Phase 1: bind-space versus animated-body placement

Read, not compared: checked 0x5112A0's center-offset and body-placement sequence in disassembly, plus 0x510300, 0x4FD050 and 0x4FC8E0. The correct body center is the animated body bone position plus its quaternion-rotated bind-space center offset. That offset is `(restEnd - restStart)/2 + authoredStartOffset`, with rest endpoints formed from unrotated ancestry translation sums plus endpoint offsets. Shape-local orientation is separately composed with the body orientation. This resolves the earlier root-basis hypothesis; the active endpoint-world-average approximation has not yet been replaced.

Added bind-translation accumulation and body-placement helpers plus unrun synthetic hierarchy/invalid-parent/rotation/zero-length checks. No build, test execution or game run. Static whitespace check passes. Shape-frame degeneracies, parameter transfer and animation-history ownership remain before runtime rig assembly.

### Shape frames and connected animation history

Read, not compared: checked retail's box shape-frame row order in 0x5107B0 disassembly and added independent capsule/box shape orientation initialization. Shape frames remain distinct from animated body orientation; singular box frames are rejected rather than fabricated.

AnimComponentV2 now captures owned NPC animated world matrices before fall output, tracks the interval between samples and copies history into the Ragdoll at the fall transition. Init clears stale model history; duplicate builds retain the previous timed sample. This is Icarus's buffer-lifetime adapter for the current/previous matrix inputs of 0x510360/0x510440. The active Verlet solver does not yet consume those snapshots. Death-frame pose selection/order still needs integration review. Synthetic lifetime/timing/orientation fixtures were added but not run. No builds or execution; whitespace check passed.
