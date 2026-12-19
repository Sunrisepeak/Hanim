# modules

hanim's library packages, a directory each; packages are `sunrisepeak.hanim.<name>`, modules `hanim.<name>` (D-292). The command `hanim` is [tools/studio](../tools/studio). In depth: [docs/engine.md](../docs/engine.md).

| Directory | Package |
|---|---|
| [hanim](hanim) | `sunrisepeak.hanim` (`import hanim;`): objects, channels, recipes, effects, programs, the Engine |
| [core](core) | `sunrisepeak.hanim.core`: deterministic time, values, curves, springs, paths, contour morphs |
| [timeline](timeline) | `sunrisepeak.hanim.timeline` and its tool `timeline/tool`: the timeline every editor shares |
| [visual](visual) | `sunrisepeak.hanim.visual`: morphs between two drawings |
| [rhi](rhi) | `sunrisepeak.hanim.rhi`: shape morphs sampled on a device |
| [skeleton](skeleton) | `sunrisepeak.hanim.skeleton` and its suite `skeleton/cts` |
