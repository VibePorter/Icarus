# People who fall (2027-01-02)

People who die or are knocked out fall as a ragdoll: rigid bodies with their own mass and rotation, held together by joints with limits, which hit the level and come to rest. It works as in retail as far as its code was read, with the data of the person. Windows game traces show falls and settling. Visual review is pending.

`MOVEMENT_Fall` starts it. `Ragdoll` (cdcAnim) takes the last animated pose, `RagdollSimulation` moves the bodies, and the pose follows them. Until the fall is over the bodies ask `COLLISION_BodyGeometry` for what is around them. People whose data has no usable rig fall with the simpler model that was there before (`Ragdoll::Apply`, joints that keep their distance).

## From retail

Read, unless it says compared.

* **Data** (`CharacterData.cpp`, `RagdollRig.h`): variants of 1 to 24 bodies, and which one a knocked out or dead person uses (0x76B500). Each body has a bone, both ends, mass, radius, and a joint to its parent.
* **Bodies** (0x5112A0, 0x5107B0): capsules and boxes, their inertia (compared), and the speed they had in the animation (0x510360, 0x510440).
* **Joints** (`RagdollJoint.h`): hinges (1), two axes (2), cones (3) and points without limits (4). Six rows each (0x502910, 0x504BF0, 0x507180, 0x509050). The angles were compared.
* **Step** (0x511BE0): 30 units are a second. Gravity 3.44, damping, 5 to 10 passes over all rows, relaxation 1, a tenth of an error undone per unit. Joints and contacts start with the forces of the step before; a contact is the same one within 10 units (0x4FA330).
* **Contacts** (0x496DC0, 0x498740, 0x4FABD0): at most 32, grouped by normal and reduced. Friction follows the pressure, and is never more than what stops the body at once.
* **Pair filtering** (0x4991C0, 0x496D50): broadphase candidates are checked against the joints linked to each body. A direct joint with its collision-enable bit clear blocks the pair. The read did not establish a bind-pose overlap rule. Contact dispatch at 0x4978C0 runs after this filter and uses the smaller surface coefficient.
* **Too fast for a wall** (0x4F92F0): up to four pushes back, else the body stays where it was.
* **Lying** (0x76F300, 0x76FB80): who has five bodies on ground flatter than 45 degrees lies, until there are two or fewer. The friction leaves out gravity, so each body also gets a push against the mean normal of that ground that cancels the pull downhill. After 5 seconds the bodies are stopped once and damped fully (1 per unit), after 60 they are put to sleep.
* **Rest** (0x513480): all bodies slower than the variant says for a second.

## Ours, or different

* The push at the start: backwards or to where there is room, more at the head.
* All limits start 85 degrees wider and close within half a second. Retail does this too (0x4736E0), but for how long comes from the graph and was not read.
* Boxes are made of up to four capsules, so their edges are round.
* Self-contact excludes parent-child pairs and rounded proxies that overlap in the bind pose. Other pairs contribute their deepest contact to the same solve as the joints and terrain. Adding the bind-pose filter recovered the Win32 steep-slope regression that failed with only the parent-child rule.
* The experimental within-rig friction mode matches the previous force by pair, position and normal, then uses it to initialize the normal and two tangential rows. The load estimate and tangent limits are local choices informed by 0x4FABD0. An iteration-bound version failed the steep-slope regression. The current version with a fixed force budget failed the 30 Hz floor penetration bound. Gameplay continues to use normal rows for these contacts. The test on unequal masses checks tangential momentum transfer and angular response.
* Rigid rigs share a substep clock. Rigs that touch are one system: joints, ground and the contacts between them are solved in the same passes, each contact starting with its force of the last step. Before that the contacts between rigs came after the joints, and pulled them up to 25 cm apart. Contacts are found at the start of a step, so a hit shows one step after bodies meet.
* A sleeping rig is part of the world for who lies on it. Closing faster than one step of gravity plus one velocity unit wakes it, and with it everyone asleep that it touches. A group that touches falls asleep together. The threshold is a local choice.
* Steps longer than 0.6 units (a fiftieth of a second) are halved: with five passes the third variant twitched on at 30 frames per second.
* Who has no body that moved more than 2 units (6 mm) for a second rests too. The second variant allows 0.05 units of speed, which lying limbs without joint limits don't reach.
* Between rigs there is no friction: with the within-rig friction rows more pairs stayed awake. A second contact point for limbs along each other didn't help either. Continuous collision between rigs, and moving doors and platforms remain open.
* Who lies on the ground: retail counts only contacts of the frame before and includes other people and objects, ours the ground of this step. Retail's clock for calming also runs for the dead who don't lie, in states that were not identified; ours only for who lies.
* The ragdoll nodes of the graphs are still passed over ([ANIMATION](ANIMATION.md)). Healing gets nobody up.
* Who has fallen doesn't stop others any more. What retail does was not read.

## Checks

Tests: `ragdoll` (made-up person: joints, malformed rigs, falls at 12 to 144 frames per second, on a slope, stairs and a pole, from 20 m), `movement` (the calculations), `health` (reading the data, also malformed), `collision_world` (what is around a body). That fallen people are no obstacle has no test. `together` drops two whole people at each other and one onto another who sleeps, at 30 and 60 frames per second: all have to rest within 30 seconds with their joints in place. The solver before fails it. The contact fixtures check the bind-pose and parent exclusions, equal and opposite momentum in a free impact, and a falling capsule rig waking a sleeping one and both settling at 30, 60 and 144 frames per second. The focused command is `python tools/research/build.py tests -R '^ragdoll' ragdoll_checks`. It passed on MSVC x64 and x86 with and without AddressSanitizer. The full `python tools/research/build.py tests` run built both games and passed 52/52 tests on x64 and 54/54 on x86, plus 48/48 and 50/50 in the standalone AddressSanitizer suites.

After merging `28183f7` and adding the opt-in friction mode, all four suites passed again (52, 54, 48, 50). Both game builds passed with `python tools/research/build.py game`. No new level run was made.

On both Windows builds, `ICARUS_WEAPON_SMOKE=1 dxhr.exe --scene det_city_sarif` passed. With `ICARUS_RAGDOLL_TRACE` pointing to a private file, it recorded two characters falling on each build. Both root bodies were stationary in the last second of each trace. The smoke run exercised gameplay falls. The wake-and-settle check between rigs used the synthetic landing fixture.

`RagdollAngles` and `RagdollShapeInertia` of the [comparison](COMPARE.md) matched retail again on x64 and x86 across 500,000 results. The new dynamic contact row was checked against the disassembly and synthetic tests. Its numerical comparison is still pending. The inverse-inertia comparison now covers 750,000 results across three seeds, both build widths and both retail precision modes. All finite cases matched within the cancellation bound. Our implementation rejected nonfinite tensors. The deliberate sign error was caught on each seed.

Offline, with the real data of a soldier on a flat floor (five variants, four pushes, 30, 60 and 144 steps per second), all 60 falls came to rest, on average after 4 to 6 seconds. Of 120 pairs (at each other, side by side, onto a sleeper, against a wall) 116 rested within 20 seconds; tiny changes in rounding made that 112. Joints were less than 3 cm apart after the first two seconds, and a pair took about 0.05 ms per frame at 60 frames per second and 0.09 ms at 30.

On stairs (five variants, eight pushes, 60 steps per second) all 40 falls rested within 25 seconds without self-contact and 36 with it; the other four, all of the second variant, lay almost still. Before the rule for who lies, about half were still sliding by 3 to 10 cm a second.

To follow a fall, set `ICARUS_RAGDOLL_TRACE` to a private CSV file; `tools/research/compare/ragdoll_trace.py` compares two of them. `ragdoll_dump.wds` and `retail_ragdoll_log.py` are meant to record one in retail with a debugger, at 0x4734E0. That was never tried.
