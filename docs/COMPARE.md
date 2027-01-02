# Comparing functions with retail

## When and how

`python tools/research/compare/compare.py` runs it. Setup: [tools/research](../tools/research/README.md).

This is step 4 of the workflow in [AGENTS.md](../AGENTS.md). A run of all functions takes about a minute. The work is in connecting a function once.

It fits calculations with clear inputs and results. It does not fit code that needs the running engine (levels, collision, sound output, rendering), or behavior that is our own design. Those need the game.

For each function:

1. Describe its address, calling convention, arguments and memory. Replace calls into the engine by stubs.
2. Call ours from the source files of the checkout, not from a copy.
3. Choose inputs in the range that the game uses, and add edge cases: zero, limits, huge values, infinity, NaN.
4. Run 100000 inputs for x64 and for Win32, then again with two other seeds. Repeat some with the x87 in 24-bit mode.
5. Put a mistake into ours on purpose. If the run does not notice it, the comparison is worth nothing.
6. Read the callers on both sides. A function that matches says nothing about what it is given.
7. Write down the result here: same, fixed, or which differences stay and why.

Run all functions again after changing one of them.

## Waiting for a comparison

`PATROL_StopAt` (0x798020): what a person does at a node of a route. `SoundRooms::Nearest` (0x495AE0): where a way for sound passes a portal. `COVER_Find` (0x679650): the best line. `COVER_Corner` (0x694760, 0x6928D0) and `COVER_Swap` (0x694380): scores and places of other cover. `COVER_Choose` (0x6EA360), `COVER_IsStillGood` (0x6EA1D0), `COVERPOINT_StandAt` (0x6E9010) and `COVER_IsFriendBetween` (0x78C860): cover of people. New calculations that were only read in retail go here, with their addresses.

## Places for people in cover (2027-01-02)

`COVERPOINT_Faces` (0x6E95C0), `COVERPOINT_CanShoot` (0x6E9970) and `COVERPOINT_ShootFrom` (0x6E9A60): 20000 inputs each for x64 and Win32, one seed, and 5000 each with the x87 in 24-bit mode. Random flags and directions. A mistake put in on purpose was noticed. All are the same, except for a few at the limit of rounding. Two differences were found and fixed: a threat exactly at the place counts as faced, and there is a place to shoot from even if the threat is behind. The callers rule that out first.

## Which cover is taken (2027-01-02)

`COVER_Rate` (0x6785F0 with 0x675590 and 0x678090): 100000 inputs each for x64 and Win32, three seeds, and 25000 each with the x87 in 24-bit mode. Random lines of 2 to 6 points, and somebody near one of their segments; more than half of them find cover. A mistake put in on purpose was noticed. All are the same, except for a few at the limit of rounding. Replaced in retail: the yaw of a direction (0x4D0E60), which asks the x87 for the arctangent. Its other callers and the choice between lines (0x679650) were only read.

## Strength of highlights (2027-01-02)

`HIGHLIGHT_Strength` (0x7161B0): 100000 inputs each for x64 and Win32, three seeds, and 25000 each with the x87 in 24-bit mode. A mistake put in on purpose was noticed. About 1 of 26 has no number in retail, because rounding takes the cosine above 1 when looking straight at something; retail then skips the outline for that frame, ours does not. All others are the same.

## Distance of sounds (2027-01-02)

`SoundDistances::At` (0x5E6950 with 0x461820): 100000 inputs each for x64 and Win32, three seeds, a quarter of them also with the x87 in 24-bit mode. A mistake put in on purpose was noticed. Only a distance that is not a number differed, and now gives the end of the curve too. The way through the rooms (0x5E2AC0, 0x5E5B90, 0x495AE0) was only read.

## Lights (2027-01-01)

`LIGHT_Color` (0x6ECDD0) and `LIGHT_Rotation` (0x6ED7B0): 100000 inputs each for x64 and Win32, three seeds, a quarter of them also with the x87 in 24-bit mode. A mistake put into each on purpose was noticed. **One difference fixed:** retail rounds the time of a key to single precision before it uses it. Ours did not, which showed when two keys were almost at the same time. Now all are the same, apart from about 1 of 250 at the limit of rounding in the 24-bit mode. The start and offset of an animation, which the callers add, were only read.

## Energy (2027-01-01)

`EnergySystem::Update` (0x65EC50, with 0x65EAF0, 0x65EBB0 and 0x65E9B0): 50000 inputs each for x64 and Win32, one seed, a quarter of them also with the x87 in 24-bit mode. **One mistake fixed:** ours ignored an amount of 0 or less, while retail still cuts the energy down to the maximum. A mistake put in on purpose was noticed. The values of the augmentations are inputs.

## Three functions for routes (2027-01-01)

Same tool and same method as below: 100000 inputs each for x64 and Win32, three seeds, a quarter of them also with the x87 in 24-bit mode. A mistake put into each of ours on purpose was noticed. Nothing had to be changed.

| Function | Retail | Result |
|---|---|---|
| `PATROL_Next` | 0x78D3F0 | Same. Whether a node can be reached is an input |
| `PATROL_Nearest` | 0x714F60 | Same |
| `PATROL_Facing` | 0x714E70 | Same |

## Ragdoll scope (2027-01-01)

Current work follows the Ghidra export without a runtime capture. `0x510300` sums endpoint pose translations, `0x5112A0` adds the authored offsets, `0x5107B0` creates bodies and joints, `0x4733F0` collects per-body position and orientation, and `0x4730A0` reconstructs the model pose. The user requested no further builds until the ragdoll behavior is restored; the endpoint-offset correction and its synthetic test have not passed a build.

The function comparator has no ragdoll case. Its existing `logarithm` case was run from the `ragdoll-physics` worktree with `-n 1000 --no-proof`: 1000/1000 x64 and Win32 results matched at 53-bit x87 precision, and 250/250 per width at 24-bit precision. That checks the tool, **not the ragdoll**.

Retail's `AnimRagdollNode::vf5` (0x4736E0) creates a `RagdollComponent` through 0x511910. The latter uses 1–24 authored rigid bodies, each with a 0x84-byte record, and 0x5112A0 creates their physics bodies. `vf6` (0x473F90) reads those bodies and the world, then writes an animation pose; `vf30` (0x472840) mixes the pose into the graph. Icarus now reads the authored body map, dimensions, masses, joint frames, joint modes and angular values, but its solver remains its own. Its health path selects ordinary death, knockout and active-count rig choices from the resource; scene-specific branches remain missing. No retail function has the same inputs and output as the solver, so comparing an isolated function would not establish equivalent falling.

The retail body records expose capsule and box dimensions and joint kinds 1–4, but the constraint implementation, collision response and timing still need decoding. The current emulator deliberately stops on calls and state that a case has not described; it cannot run the full physics world as a single function. A live game check is also needed for the final pose and contacts. Until these are done, the fall is **not compared with retail**.

For a future trajectory comparison, `0x4733F0` copies each rigid body's position and orientation into a 0x30-byte record. At `0x4734E0`, before the epilogue, `EBX` is the animation node, `EBX+0x28` is the count and `EBX+0x30` points to those records. The first eight floats of each record are position and orientation. The following WinDbg commands attach a script to that address; put the log in the private research workspace and replace `<absolute-repo-path>` with the checkout path. The syntax follows [Microsoft's breakpoint](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/methods-of-controlling-breakpoints), [script file](https://learn.microsoft.com/en-us/windows-hardware/drivers/debugger/-----------------------a---run-script-file-) and [`.for`](https://learn.microsoft.com/en-us/windows-hardware/drivers/debuggercmds/-for) documentation.

```text
.logopen C:\private-research\ragdoll-retail.txt
bp DXHRDC+0x734e0 "$$>< <absolute-repo-path>\tools\research\compare\ragdoll_dump.wds"
g
```

After the fall, break and close the log with `.logclose`. `tools/research/compare/retail_ragdoll_log.py` converts the marked dump to CSV. Set `ICARUS_RAGDOLL_TRACE` to a private CSV path for the Icarus body centers. `tools/research/compare/ragdoll_trace.py` compares centers by sample and body. A comparison is meaningful only after confirming the initial pose, variant, impulse, geometry and time steps match; the retail dump records update order but not elapsed time. Icarus does not have independent body rotation yet, so the two orientation traces cannot be compared. These capture tools are newly written and **have not been run** under the current no-verification instruction.

## Four functions for enemies and weapons (2027-01-01)

Same tool and same method as below: 100000 inputs each for x64 and Win32, three seeds, a quarter of them also with the x87 in 24-bit mode. A mistake put into each of ours on purpose was noticed.

| Function | Retail | Result |
|---|---|---|
| `StepNoise::Radius` | 0x461820 | Same, nothing changed |
| `dtp::ReactionCurve::Seconds` | 0x64A970 | Same, nothing changed. Inputs at a step of the curve can fall to either side |
| `SightShape::Contains` | 0x648CC0 and 0x648420 | Same, nothing changed. About 1 of 10000 points is nearer to a side than retail can round. Shapes had 0.03 to 8 times their range as width and height, as retail gets coarse beyond that |
| `Weapon::SpreadOf` | 0x761AA0 | Same, after a fix. The random numbers come from the input |

Fixed, the first two with a synthetic test:

* If the outer rings have no weight, about 1 of 3000 random inputs still hit the outermost one, as ours subtracted and lost digits. Retail adds up. The test fails without the fix.
* The spread of people used an assumed width of the picture, 0.5 at a distance of 1. Retail takes the tangent of half the horizontal field of view in `GlobalPlayerInfo` (+0xC90, 75 degrees), which is 0.77. They were about 1.5 times too accurate.
* The spread of the player went to the upper edge of the picture. Retail multiplies with the aspect ratio (0x617E00), so it goes to the side, 1.78 times as far at 16:9. That the angle it uses is the vertical one was read in 0x6A15C0 and 0x6A04B0. The four lines around the reticle follow.

The last two are in what surrounds the rings. They were **read in the code**, as the tool replaces the field of view. So were the callers: the halved widths (0x649140), the squared distance (0x64B590), and the speed and radius of steps (0x781E50).

## Four functions (2027-01-01)

A local tool runs single functions of the 32-bit retail executable in an emulator (Unicorn 2.1.4) and ours, from the source files of this checkout, with the same inputs. The game is not started. The tool is `compare/compare.py` in [tools/research](../tools/research/README.md). It needs the executable from your own copy of the game, which is not part of this repository.

| Function | Retail | Result |
|---|---|---|
| `lineHitsTriangle` | 0x48F920 | Same, after a fix |
| `logarithm` of a face rotation | 0x466480 | Same, after a fix |
| `vary`, with the random numbers of 0x6010D0 | 0x5F00E0 | Same, nothing changed |
| `SoundPlexStitching::FindSwitch` | 0x5F8A90 | Same, after a fix. FMOD is replaced by stubs |

"Same" means 100000 inputs each for x64 and Win32 with a fixed seed, and again with two other seeds, within a small allowance for rounding. None is needed for FindSwitch. A quarter of them also ran with the x87 in 24-bit mode, which a DX9 renderer can leave behind; FindSwitch may then be 2 ticks of 1/48000 s off. A mistake put into each of ours on purpose was noticed.

Fixed, each with a synthetic test that fails without the fix:

* A line hit a triangle if the sums overflowed to something that is no number. Retail finds no hit. Only absurdly long lines can do this.
* Turns of a face bone below 0.86 degrees are none in retail, ours turned them. For a negative w retail turns the long way round. This alone would have spoiled every face, because retail turns all signs around before (0x4665A0) and ours did not. Both are as in retail now.
* The end of automatic fire was often one tick off, as ours rounded where retail cuts off, and chose another point at the very end of a round.

Differences that stay:

* With infinite inputs, retail sometimes gives NaN where ours gives a number: the unused w of a normal, and a varied volume.
* Retail never returns from FindSwitch if all points have the same time and have passed. Ours does.
* Read in the code only: the caller of FindSwitch (0x7711F0) takes the wave of the point before if the chosen one has a window. Ours takes that of the point itself. All 19 shipped Stitchings have the same end wave at all points, so it makes no difference there.

Not checked: the callers of these functions, which were only read (that 0x4665A0 turns the signs around was also seen in the emulator), what FMOD does with the times, and anything in the running game. The DX9 setting was read in the code, not followed to where the device is created.

Checks: MSVC 2022, RelWithDebInfo, Rust off. All configured tests pass: 49 for x64, 51 for Win32, and 45 and 47 with AddressSanitizer. The game builds for both widths. Linux was not run.

Pending ragdoll comparisons (not executed under the no-run constraint): `RagdollShapeInertia` against 0x50A440/0x50A570, `InvertRagdollInertia` against 0x4F8730, and tensor rotation against the 0x512AF0 matrix chain. Include minimum-dimension boundaries and non-diagonal inertia; portable nonfinite rejection is intentional and must be separated from retail valid-input comparisons.

Additional pending ragdoll comparisons: angular scalar preparation against 0x501CC0 (including exact stop equality, motor direction and predictive activation), stop classification from 0x507930, timestep residual against 0x512650 and acceleration writeback against 0x513480. New fixtures are authored but unrun.

Pending terrain row comparisons: 0x50EA40 tangent basis and the static-terrain branch of 0x4FA450, including one versus multiple points, friction-disabled flags, restitution threshold equality and signed separation allowance. Current fixtures are unrun; material preparation and actual collision manifolds are outside this helper.

Pending terrain geometry comparisons: `CollideCapsuleSegmentContacts` against 0x493410/0x493BF0/0x4932E0 (face interiors, sphere regions, exact tangency, edge flags, degenerate axes and nearly parallel closest segments), and `ReduceRagdollTerrainContacts` against 0x496DC0 and 0x498740 reduction. In particular, verify the sphere region rewrite's floating-point boundaries. Static source review is not a retail comparison.

Pending step-policy comparison: `PrepareRagdollSteps` against MultibodyClient::vf7 (0x4C7EF0), preserving the mode and quiet-time state across a sequence and observing both world-step calls. Inputs must use retail time units; do not compare seconds directly. New fixture is unrun.

Pending initialization comparison: `RagdollInitialLinearVelocity` against 0x510360 with distinct endpoint motion, missing pose histories, endpoint fallback indices and 30-based time conversion. Nonpositive/nonfinite timestep rejection is a portable-boundary decision. New fixtures are unrun.

Pending angular initialization comparison: both 0x510440 branches, covering noncommuting quaternion products, quaternion-sign equivalence, endpoint cross-product sign, timestep scaling only in the distinct-endpoint branch, and strict per-component near-zero thresholds. New fixtures are unrun.

Pending bind/placement comparisons: `AccumulateRagdollBindTranslations` against 0x510300, preserving child-to-root float addition order, and `PlaceRagdollBody` against the 0x5112A0 setup/tail sequence with differing body and endpoint bone orientations. Include nonzero authored start/end offsets and zero endpoint length. Fixtures are authored but unrun.

Pending shape-frame comparison: `RagdollShapeOrientation` against 0x5107B0's capsule/box branches, including near-antiparallel capsule directions and box directions approaching the model-y singularity. Pose-history ownership needs synthetic and engine integration checks rather than an isolated retail numerical comparison. New fixtures are unrun.
