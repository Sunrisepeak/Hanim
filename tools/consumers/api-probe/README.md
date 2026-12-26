# Consumer: hanim's authoring API

A project outside the repository whose only dependency is `hanim`: what an author writes compiles, runs and says why it fails, in `dev` and `release`.

```cpp
import std;
import hanim;
using namespace std::chrono_literals;

auto animation = hanim::anim::morph(source, target)
    .duration(600ms)
    .easing(hanim::ease::linear)
    .with_effect(hanim::fx::blur(0, 8));
auto played = hengine.play(animation);
if (!played) { report(played.error()); return; }
```

```sh
mlibs-devtools consumer hanim-api --output report.xdef.json --keep-project
```

- **Graph**: no interface, specification, renderer or device package is resolved; the source's lock files stay as they are.
- **Behaviour**: geometry, transforms, the order of effects, seeking, live and frozen captures, nesting, channels of their own timing, retarget and restore.
- **Refusals**: foreign, stale and unresolved objects, limits on nodes and depth, writes that conflict.

It makes no claim about a device's speed or about platforms it is not run on. The consumer that also draws is [hanim-play-consumer](../play/README.md).
