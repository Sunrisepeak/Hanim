# hanim.visual

hanim's bridge to mrender: every tie of hanim to the renderer is in this package; the core knows no renderer.

```cpp
import hanim.visual;          // matter and morph of two drawings, ink (trim, repeat, matte, ranges)
import hanim.render.vector;   // a program's frames recorded into mrender's display list
import hanim.svg;             // feature `svg`
import hanim.lottie;          // feature `lottie`
```

| It offers | What |
|---|---|
| Matter and morph | A range of a display list taken apart into pieces, matched by node, meaning and glyph, and drawn between two drawings as a function of time; `vertex_path`, `turn` |
| Recording | `PreparedVector` and `PreparedVectorProgram` record frames with their materials and effects, all or nothing |
| SVG | mlibs.svg's tree as one object whose parts keep their element ids; what a part cannot hold is refused at its line |
| Lottie | A file mapped to hanim's values, any frame in any order; `bake` writes a drawing over time as Lottie |
| Ink | A path drawing itself on, repeats, track mattes, styled glyph ranges |

It knows display lists, not views; who owns a node's keys and decides when a drawing changes is the view runtime's. GPU scheduling, pixel-domain object transport and material history across a retarget are not covered. The contracts: [docs/visual.md](../../docs/visual.md).

`mcpp test -p sunrisepeak.hanim.visual`
