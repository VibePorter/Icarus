# Next steps

What works and what is missing is in [docs/STATUS.md](docs/STATUS.md), the longer plans in [docs/ROADMAP.md](docs/ROADMAP.md). Tasks are [issues](https://github.com/VibePorter/Icarus/issues), and [AGENTS.md](AGENTS.md) says how to take one. This file has only the goal and the order.

## Goal

Everything that the opening level (`det_sarifhq_rail_tutorial`) needs, from New Game to its exit.

## Order

1. The rest of the effects of objects: particles of the scenery that no object starts: [#3](https://github.com/VibePorter/Icarus/issues/3). Those that objects start are done, apart from a type of unknown purpose
2. Cover: doorways, cover of objects, blind fire and the camera over the shoulder: [#4](https://github.com/VibePorter/Icarus/issues/4)
3. The remaining functions and steps [#14](https://github.com/VibePorter/Icarus/issues/14), then hacking [#6](https://github.com/VibePorter/Icarus/issues/6)
4. Stealth [#5](https://github.com/VibePorter/Icarus/issues/5), physics of objects [#9](https://github.com/VibePorter/Icarus/issues/9), projectiles [#8](https://github.com/VibePorter/Icarus/issues/8), radar [#10](https://github.com/VibePorter/Icarus/issues/10)
5. The exit and the first objective after it: [#25](https://github.com/VibePorter/Icarus/issues/25)

All other issues labelled [`ready`](https://github.com/VibePorter/Icarus/issues?q=is%3Aissue+is%3Aopen+label%3Aready) can be done at any time. The Vulkan renderer [#27](https://github.com/VibePorter/Icarus/issues/27) waits for the RHI [#26](https://github.com/VibePorter/Icarus/issues/26).

## In progress

* Ragdolls as in retail: [#28](https://github.com/VibePorter/Icarus/issues/28). Rigid rigs fall, collide, and wake one another in synthetic checks. Details are in [docs/RAGDOLL.md](docs/RAGDOLL.md)
