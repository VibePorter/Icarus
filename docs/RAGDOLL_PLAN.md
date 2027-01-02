# Restore retail ragdoll behavior

This is the execution plan, not a completion report. Worktree: ragdoll-physics. No builds, tests, emulator comparisons or game execution under the current user constraint. Research scripts and static source checks remain allowed. New calculations and fixtures are unverified until the verification phase.

## Completion definition

Death and knockout must create the authored retail variant from the current animation, advance independently rotating rigid bodies with retail timing, mass properties, joints and contact response, and reconstruct the animation hierarchy from the simulated pose. The active authored path must have no Verlet center-distance projection, arbitrary directional push, frozen-low-pose rule or feet-height floor clamp. Scene/graph-dependent variant choices, initial velocities, graph limit/force ramps, sleeping and lifecycle behavior must be accounted for. A full-restoration claim additionally requires retail comparisons and runtime observation; authored code alone does not establish parity.

## Execution order and acceptance gates

| Phase | Work and source | Gate before moving on |
|---|---|---|
| 1. Audit timing, units and initialization | 0x4C7EF0, 0x511910, 0x5112A0, 0x5107B0, 0x510100; trace caller time conversion, mass and inertia scales, body/shape frames, pose translation convention and initial velocities | Document every conversion and owning update phase; retain missing variant parameters; write timing and initialization fixtures. No invented solver constants. |
| 2. Build the runtime rig | Runtime body position/quaternion/velocity, inverse mass and local inertia, collision shapes and local joint frames; 0x4FFB30/0x500890/0x508BC0/0x5006F0 | One synthetic pose initializes all authored body and joint kinds, including a world parent and unsimulated bones. Shape-local and body-local frames stay distinct. |
| 3. Complete joint preparation | Coordinate evaluation 0x4FE1F0 and related functions, cone 0x5076F0, row generators 0x509050/0x504BF0/0x507180, scalar terms 0x501CC0 | Complete hinge, two-axis, cone and free joints, stop equality, motors, torque side effects and graph ramps. No joint silently falls back to center distance. |
| 4. Complete collision/materials | Capsule 0x493410/0x493BF0, box 0x492880 and clipping helpers; grouping/reduction 0x496DC0/0x498740; material/force path 0x4FABD0; rows 0x4FA450 | Generate both capsule and box contacts against world geometry; preserve edge flags/materials; implement sliding/static/torsional friction, restitution, self/pair exclusions, moving contacts and post-integration correction. Record any unimplemented geometry explicitly. |
| 5. Connect the island update | 0x511BE0 -> 0x512FC0 -> 0x5122C0/0x512650/0x512D00 -> 0x513480/0x4F92F0 | Active authored bodies use forces, damping, world inertia, rows and acceleration writeback with retail step policy and iteration settings. Include sleep/wake, force clearing and correction failure behavior. |
| 6. Reconstruct the animation pose | 0x4733F0/0x4726F0/0x4730A0/0x473F90, AnimComponentV2 and graph settings | Simulated orientations and centers drive local animation corrections; preserve non-body descendants, root placement and blending; no link-alignment substitute. |
| 7. Validate when execution is permitted | Focused synthetic checks, x86/x64 builds, ASan, compare harness, private retail/Icarus traces and visual checks | Explain or fix every comparable numerical difference; check ordinary death, knockout, every joint/shape kind, stairs/slopes/walls, low poses, frame-rate changes, multiple bodies, unload/reload and recovery. Update MOVEMENT/COMPARE/STATUS with measured results. |

## Current inventory

The active code is still the approximate Verlet fall. Authored helpers exist for inertia, quaternion operations, damping, anchor/angular rows, scalar limit/motor terms, acceleration bias/writeback, terrain normal/friction rows, capsule/triangle contacts and contact grouping/reduction. The world adapter preserves face metadata and returns owned snapshots. These are components, not integrated restoration, and their new fixtures are unrun. Box clipping, material preparation, full joint coordinate generation, graph ramps, body/shape initialization, island integration and animation reconstruction remain open. `AnimRagdollNode` itself remains a stub.

## Phase 1 findings (read, not compared)

- 0x4C7EF0 accepts engine time units, with thresholds 1.1538461446762085 and 2.0. It enters two-half-step mode on a slow update and leaves it after 90 accumulated quiet units. Both half steps use the same half duration; the first preserves persistent forces. Caller conversion is confirmed at 0x631416..0x631458: measured seconds times double 30.0, rounded to float, then clamped to 2 before the virtual call. `PrepareRagdollStepsFromSeconds` now expresses that boundary; active integration remains open.
- 0x5112A0 multiplies raw body mass by variant +4 and the double 0.009999999776482582. 0x5107B0 separately scales shape inertia using component +0x1394 (variant +0x2C) before assigning body mass. Mass scaling and inertia scaling must not be collapsed into one parameter.
- 0x4F90F0 initializes new physics bodies at identity orientation. 0x5107B0 constructs and rotates shape mass properties, while 0x510100 subsequently restores each body's animation-derived world position and orientation. Initializing a shape basis and a body quaternion as the same frame would apply rotation twice.
- Retail graph processing (0x4736E0) changes limits and force bounds over time in 30-based animation units. Those controls are missing from the active fall.

Next action: finish phase 1's body/shape transform and angular-velocity audit, then use that contract to build runtime rig state. Caller time conversion is traced; initial linear velocity is implemented but disconnected. Keep this document current rather than appending another disconnected-helper milestone as completion.

### Phase 1 progress: caller units and translation history

Read 0x631190 through lookup, then checked disassembly at 0x631416..0x631458. Both caller and world step clamp time; Icarus's seconds boundary must preserve the float store between multiplication and clamp. Added `PrepareRagdollStepsFromSeconds` and synthetic 60 Hz/clamped-slow-update fixtures.

Read 0x510360 and checked its subtraction/division/average sequence in disassembly. It averages current-minus-previous translation velocities for the selected endpoint bones, divides by measured seconds times 30, and returns zero if either pose matrix array is missing. Added `RagdollInitialLinearVelocity` and fixtures for endpoint averaging, timestep scaling and missing history. Nonpositive/nonfinite time is explicitly rejected at the portable boundary. The runtime still needs to retain animation history and supply the correct fallback endpoint indices; the old directional push remains active until that integration is replaced.

Research also reached 0x510440: angular initialization has separate same-bone quaternion and two-endpoint branches. These must be decoded with their quaternion helpers and argument conventions before implementation. No angular formula has been guessed or connected. No build, test execution or retail emulator run occurred; whitespace check passed.

### Phase 1 progress: angular initialization

Read 0x510440 with full disassembly and followed 0x4CEA10 (quaternion inverse), 0x469180/0x4CE860 (product), 0x4CEAC0/0x465F20 (shortest rotation vector), 0x45F990 (componentwise division) and 0x4CD420 (strict component threshold). Added both angular initialization branches to `RagdollInitialize.h`.

For distinct endpoint bones, retail averages their center-relative endpoint vectors across current/previous poses, crosses that average with its change per seconds-times-30, and divides by the average vector's squared length. It returns zero when every average component is strictly inside +/-6.103515625e-5. For the same bone, it returns the shortest rotation vector of current quaternion times inverse previous quaternion. Disassembly confirms this branch returns without any timestep division; the implementation preserves that distinction instead of imposing a uniform angular-velocity formula.

Added unrun synthetic sign, timestep, zero-length, quaternion inverse, equivalent-sign quaternion and missing-history fixtures. These branches are not connected to the active fall. The remaining phase-1 gate is body/shape transforms and ownership of animation history; stage 2 then assembles runtime state. No build, test execution or emulator comparison was performed.

### Phase 1 progress: bind sums and body placement

Followed shape-local orientation setter 0x4FD050 and world-shape update 0x4FC8E0. Shape-local orientation at shape +0x30 is composed with body orientation at body +0x90; it is not the body's orientation itself. 0x510300 obtains endpoint setup positions by summing model bind translations from child to root without rotations. In 0x5112A0, disassembly at 0x51171F..0x51174A stores `centerOffset = (restEnd - restStart) / 2 + authoredStartOffset`. The tail at 0x511889..0x511902 then computes `bodyCenter = animatedBonePosition + rotate(animatedBoneQuaternion, centerOffset)` and 0x510100 installs that center/quaternion. Endpoint setup positions already contain their authored offsets.

Added `AccumulateRagdollBindTranslations` and `PlaceRagdollBody` with owned output and malformed-input checks. Synthetic fixtures cover a hierarchy, cycles, invalid ancestry, rotated body-bone placement, zero-length bodies and transactional rejection. No builds or execution. This resolves the body-center equation and supersedes the earlier hypothesis that the character root basis should determine body-center offsets. The active approximate path still uses the old endpoint averaging; switching it is part of runtime rig assembly, not this helper addition.

Remaining phase-1 work: exact shape-frame construction (especially the box frame's degenerate direction), complete parameter transfer, and animation-history ownership at the update/build boundary. Then assemble runtime body/shape/joint records in phase 2 and connect them through phases 3?6. Do not mark the active fall restored on the basis of initialization helpers.

### Phase 1 progress: shape frames and owned pose history

Checked 0x5107B0's box setup in disassembly (0x5108C8..0x510987). It normalizes the endpoint direction as the first matrix row, forms the third row from direction cross model y, and the second from third cross first; 0x4CD8B0/0x4CF610 convert that row frame to the shape-local quaternion. Capsule setup uses 0x4CF900 to align local z with the endpoint direction. Added `RagdollShapeOrientation` and unrun orientation/antiparallel/singular-box fixtures. Singular boxes are explicitly rejected at the portable boundary rather than supplied an invented basis.

Added the owned `RagdollPoseHistory` adapter and connected it to AnimComponentV2. NPC animation updates accumulate sample time; completed animated world transforms are recorded before ragdoll output. Rebuilds without an update replace the current sample without inventing a zero-time prior sample. Model Init clears history. Fall copies snapshots into the Ragdoll object and releases the standing component's copies. This connects history ownership, not new solver behavior. Added unrun snapshot interval, duplicate-build and copy-lifetime fixtures.

Phase 1's core time, velocity, placement and shape-frame calculations are now authored. Phase 2 must assemble and consume them in runtime body/shape/joint records. Still resolve transition ordering (which completed animated pose retail selects on the actual death frame), parameter transfer, and missing-history cases during integration; no parity claim is supported yet. No build, test execution or retail/game run occurred; whitespace check passed.
