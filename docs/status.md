# hanim's status

## Labels

Each package's manifest says its label (`maturity`). Stable: kept source-compatible within 0.1.x. Preview: complete within its stated scope, its interface may change. Experimental: ships with its target and gap written.

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| Values, curves, channels, programs, the engine, the visual representation, the timeline, the recipes ([each through its course](recipes.md)) | stable | `hanim.core`, `hanim`, `hanim.visual`, `hanim.timeline` | [timeline_test](../tests/core/timeline_test.cpp), [recipes_test](../tests/program/recipes_test.cpp) |
| Springs and soft bodies through `mlibs.dynamics` | stable, on a preview package (`lower`) | `hanim` | [drive_test](../tests/engine/drive_test.cpp), [deform_test](../tests/library/deform_test.cpp) |
| Skeletons: rigs, clips, blend spaces, inertial transitions, reaches, motion matching | preview | `hanim.skeleton` | [skeleton_test](../modules/skeleton/cts/tests/skeleton_test.cpp), [matching_test](../modules/skeleton/cts/tests/matching_test.cpp), [gltf_test](../modules/skeleton/cts/tests/gltf_test.cpp) |
| GPU batch evaluation, the studio | preview | `hanim.rhi`, `hanim.studio` | [shape_webgpu_test](../modules/rhi/tests/shape_webgpu_test.cpp), [the studio's recipes_test](../apps/hanim/tests/recipes_test.cpp) |
| State machines (`machine`, over the preview `mlibs.statechart`), the page's player | preview | `hanim`, `hanim.player` | [machine_test](../tests/machine/machine_test.cpp), [player_test](../apps/player/tests/player_test.cpp) |

## Known limitations

- **State machines' base** (part): `machine` runs on `mlibs.statechart`, a preview package.
- **Document characters** (part): no morph targets' weights and no feet standing on the ground.
- **A page's player** (application): refuses formulas, graphs, 3D worlds, combinations and relations, which are the studio's.
- **The player's size** (application): the WebAssembly program is larger than Rive's lite runtime ([the player's measurements](../apps/player/README.md)).
- **GPU batches** (specialised): path noise is refused and sampled on the CPU.
