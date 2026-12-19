# hanim's status

## Labels in 0.1

Each package's manifest says its label (`maturity`, D-189). Stable: kept source-compatible within 0.1.x. Preview: complete within its stated scope, its interface may change. Experimental: ships with its target and gap written (D-199).

| Capability | Label | Packages | Evidence |
|---|---|---|---|
| Values, curves, channels, programs, the engine, the visual representation, the timeline, the 40 recipes ([each through its course](recipes.md)) | stable | `hanim.core`, `hanim`, `hanim.visual`, `hanim.timeline` | [timeline_test](../modules/core/tests/timeline_test.cpp), [recipes_test](../modules/hanim/tests/program/recipes_test.cpp) |
| Springs and soft bodies through `mlibs.dynamics` | stable, on a preview package (`lower`) | `hanim` | [drive_test](../modules/hanim/tests/engine/drive_test.cpp), [deform_test](../modules/hanim/tests/library/deform_test.cpp) |
| Skeletons (the parts Quay uses: rig, clips, skinning driven) | preview | `hanim.skeleton` | [skeleton_test](../modules/skeleton/cts/tests/skeleton_test.cpp), [gltf_test](../modules/skeleton/cts/tests/gltf_test.cpp) |
| GPU batch evaluation, the studio | preview | `hanim.rhi`, `hanim.studio` | [shape_webgpu_test](../modules/rhi/tests/shape_webgpu_test.cpp), [the studio's recipes_test](../tools/studio/tests/recipes_test.cpp) |
