# People who fall (2027-01-02)

People who die or are knocked out fall as a ragdoll: rigid bodies with their own mass and rotation, held together by joints with limits, which hit the level and come to rest. It works as in retail as far as its code was read, with the data of the person. **Nobody has seen it in the game yet**.

`MOVEMENT_Fall` starts it. `Ragdoll` (cdcAnim) takes the last animated pose, `RagdollSimulation` moves the bodies, and the pose follows them. Until the fall is over the bodies ask `COLLISION_BodyGeometry` for what is around them. People whose data has no usable rig fall with the simpler model that was there before (`Ragdoll::Apply`, joints that keep their distance).

## From retail

Read, unless it says compared.

* **Data** (`CharacterData.cpp`, `RagdollRig.h`): variants of 1 to 24 bodies, and which one a knocked out or dead person uses (0x76B500). Each body has a bone, both ends, mass, radius, and a joint to its parent.
* **Bodies** (0x5112A0, 0x5107B0): capsules and boxes, their inertia (compared), and the speed they had in the animation (0x510360, 0x510440).
* **Joints** (`RagdollJoint.h`): hinges (1), two axes (2), cones (3) and points without limits (4). Six rows each (0x502910, 0x504BF0, 0x507180, 0x509050). The angles were compared.
* **Step** (0x511BE0): 30 units are a second. Gravity 3.44, damping, 5 to 10 passes over all rows, relaxation 1, a tenth of an error undone per unit. Joints and contacts start with the forces of the step before; a contact is the same one within 10 units (0x4FA330).
* **Contacts** (0x496DC0, 0x498740, 0x4FABD0): at most 32, grouped by normal and reduced. Friction follows the pressure, and is never more than what stops the body at once.
* **Too fast for a wall** (0x4F92F0): up to four pushes back, else the body stays where it was.
* **Rest** (0x513480): all bodies slower than the variant says for a second.

## Ours, or different

* The push at the start: backwards or to where there is room, more at the head.
* All limits start 85 degrees wider and close within half a second. Retail does this too (0x4736E0), but for how long comes from the graph and was not read.
* Boxes are made of up to four capsules, so their edges are round.
* Bodies of a ragdoll pass through each other, other people and their own parts (0x4978C0 was not ported). Doors and platforms that move don't push or carry them.
* On steep slopes they creep down. Retail's friction should do the same, as it leaves out gravity.
* The ragdoll nodes of the graphs are still passed over ([ANIMATION](ANIMATION.md)). Healing gets nobody up.
* Who has fallen doesn't stop others any more. What retail does was not read.

## Checks

Tests: `ragdoll` (made-up person: joints, malformed rigs, falls at 12 to 144 frames per second, on a slope, stairs and a pole, from 20 m), `movement` (the calculations), `health` (reading the data, also malformed), `collision_world` (what is around a body). That fallen people are no obstacle has no test.

`RagdollAngles` and `RagdollShapeInertia` of the [comparison](COMPARE.md) give the same as retail. What waits is listed there.

Offline, with the real data of a soldier on a flat floor: five variants, four pushes, 30, 60 and 144 steps per second. 58 of 60 came to rest within 16 seconds, mostly 3 to 6. Two with the third variant went on twitching at 30 steps per second. Joints came apart by up to 25 units (8 cm) in the first moment, and a step took about 0.03 ms.

To follow a fall, set `ICARUS_RAGDOLL_TRACE` to a private CSV file; `tools/research/compare/ragdoll_trace.py` compares two of them. `ragdoll_dump.wds` and `retail_ragdoll_log.py` are meant to record one in retail with a debugger, at 0x4734E0. That was never tried.
