# Animation documents

`<name>.animation.xdef.json` (version 1) holds a stage, its objects and its program. `hanim.document` reads it, makes
it in an engine and records any moment of it; the studio and a page's player read through the same package, so what a
document means is written once.

```cpp
auto document = hanim::document::read(text, {});              // or every problem, each at its JSON pointer
auto player   = hanim::document::Player::open(std::move(*document));
player->record(seconds(0.5), list);                          // the stage at 0.5 s, a display list
```

A stage has a `size` in pixels and a `background`; each object an `id`, a `shape` about its origin, a `fill` and/or a
`stroke`, a place (`at`, `rotation` in degrees, `scale`) and `hidden` (drawn only from its first step to its last).
The program is one step or a composition. An object whose first step is an entrance is not on the stage before it;
objects are drawn in document order. Reading is whole or refused whole, with a syntax error at its line and column.

| Part | What it holds |
|---|---|
| `shapes` | `rect`, `circle`, `ellipse`, `polygon`, `star`, `path` (SVG path data, holes included), `text`, `formula`, `graph` |
| `picture` | A file (PNG, JPEG, WebP, moving WebP or PNG; 64 megapixels of frames a document at most) or another animation inside this one; SVG and Lottie export refuse it |
| `combine` | One outline from others' at every moment: `unite`, `subtract`, `intersect`, `exclude`; an object like any other |
| `links` | Relations found at every moment: `at` a world node seen by the camera or a coordinate of another object, a `line`, a `trace` |
| `text` | A line in a variable font, whole or `split` in letters or words; `face` `mono` for code |
| `inside` | An object drawn only where another's outline is at that moment (wipe, spotlight, film in letters) |
| `fill` | A colour, or a linear or radial gradient; a morph carries one gradient into another |
| `composing` | `sequence`, `parallel`, `stagger`, `wait`, `loop` (`alternate`), `marker` |
| `moves` | `move_to`/`by`, `rotate_to`/`by`, `scale_to`/`by`, `fill_to`, `fade_to`, `morph`, `drop`, `arc_to`, `swap`, `reorder`, `turn` |
| `entrances`, `cues` | hanim's recipes by name ([recipes.md](recipes.md)) |
| `ease` | A curve by name, `cubic-bezier`, `steps` or a `spring` that takes as long as it takes to settle |
| `emitters` | Particles at a place or on a moving object, from a moment or a marker on |
| `look` | What the picture is seen through: `night`, or `bloom`, a `shutter`, `exposure`, `vignette`, haze; lamps by `glow` and `reach` |
| `stage` | `view_to` (the plane moved, scaled and turned), `rewind` |
| `world` | A 3D stage behind the plane: meshes, light and a camera |
| `cloud` | Tens of thousands of points of light as one node |
| `character` | A glTF figure that walks, looks and reaches |

`hanim document.format --part <name>` tells each part with an example the tests read. An object's `opacity` is the whole
object's, apart from its fill: `fade_to` sets it, an exit leaves it at 0, an entrance brings it back. Steps on
different things of an object may overlap; two on the same one are refused, each with the step it meets.

## What a host adds

Formulas, graphs, combined outlines, relations, a 3D world with its camera and characters need a text engine, a mesh
pass, a skeleton and the geometry that combines. A host that has them gives them as `Extensions`; the studio gives all
of them. A host that lacks one refuses a document that asks for it, at that place, saying what to do instead.

- **Combine.** `{"combine": {"how": "subtract", "of": ["card", "lens"]}}` keeps the operands' curves (`mlibs.geom`
  regions), has its own paint and steps, clips, draws on and morphs like any path; a ring is refused with its path. A
  combination is recomputed only when something it is made of changed ([combine_cost_test](../modules/document/tests/combine_cost_test.cpp)).
- **Relations.** `"at": {"node": "spark"}`, `"line": ["dot", "pen"]` and `"trace": {"of": "pen", "from": "start"}` are
  found from the others at the moment asked for, so a sought moment is the played one. A ring, or a step that would
  move what is taken, is refused.
- **Pictures.** A `picture` shows its own `start` + `speed` × t, held at its ends unless it loops. Pictures of
  animations go 4 deep and 32 at most; a file is beside the document.
- **Inside.** `"inside": "<object id>"` clips to that object's outline with antialiased edges; a pixel outside names no
  object.
- **World.** `{"camera", "light", "nodes": [{"id", "mesh": …, "color", "roughness", "metallic", "at", "rotation", "scale"}]}`,
  with the steps `place_to`, `turn_to`, `turn_through`, `scale3_to`, `color3_to`, `place_through` and the camera's
  steps. A point may follow a node or a figure's joint. It is drawn by mrender's mesh pass under the plane's display
  list, and a pixel of it names the node (`Studio::world_at`).

## Characters

A node whose mesh is a skinned glTF may have a `character`; its pose at a moment is a function of the time and of
where the nodes it names are (`hanim.skeleton`'s `Performer`).

| Key | What it says |
|---|---|
| `plays` | `{clip, start, speed, loop, fade}`: the file's clips, each gone over to in `fade` seconds |
| `turns` | `{joint, keys}`: joints turned beyond what plays |
| `looks` | A joint that looks at a node or a place, the ones above it sharing the turn |
| `reaches` | A joint brought to a node or a place by the joints above it (two: a limb, more: a chain) |

What hangs on a joint in the file goes with it; a name that is not there is refused with the nearest one.
`document.character` reads the pose at a moment and `document.key` keys a joint there. Not covered: morph targets'
weights, root motion (the node is moved by steps) and feet that stand on the ground.

Limits: the version is 1; an object's shapes are the plane's. Tests: `mcpp test -p sunrisepeak.hanim.document`,
`-p sunrisepeak.hanim.studio`.
