# The `hanim` command

The package `sunrisepeak.hanim.studio` ([apps/hanim](../apps/hanim)) checks, samples, renders and edits animation
without a GUI. Every answer is records, a line each, the data first and the result last; exit 0 done, 1 the document
or the work failed (with the ways out), 2 arguments that make no request. `hanim mcp` offers the same operations to
an MCP client.

| Subject | Module | What it does |
|---|---|---|
| `document` | `hanim.studio` | Check, sample, point into, vary, render and export animation documents ([documents.md](documents.md)) |
| `timeline` | `hanim.timeline.tool` | Check, read at a moment, edit and take an edit back ([timeline.md](timeline.md)) |
| `machine` | `hanim.machine.tool` | Check, try a moment of a trial and edit state machines ([machine.md](machine.md)) |
| `rig` | `hanim.rig.tool` | Check, pose, draw, edit and paint two-dimensional rigs ([rig.md](rig.md)) |

Each has a catalog (`studio`, `timeline`, `machine` and `rig` `.ops.xdef.ts`) and a task guide beside its generated
listing.

```sh
hanim document.check  --file examples/bounce.animation.xdef.json     # duration, tracks, markers, or every problem
hanim document.sample --file examples/bounce.animation.xdef.json --at 0.5 --at 2
hanim document.render --file examples/bounce.animation.xdef.json --out /tmp/bounce --to webp --fps 30
hanim document.set    --file examples/bounce.animation.xdef.json --pointer /objects/1/fill --value '"#3366ff"'
hanim timeline.at     --file examples/reel.timeline.xdef.json --time 1s
```

`document.at` gives the steps governing a moment, `document.vary` renders variants side by side, `document.export`
bakes a document to Lottie, and `document.render --device cpu` gives the same bytes on every machine.

## Designed subjects

Given a directory, `Documents`, `Timelines`, `Machines` and `Rigs` are designed subjects (`meng.agent.design@1`), so
a generic editor or an agent reads them without knowing hanim.

- **Nodes and properties.** A document is a tree (`<doc>/objects/<id>`, `<doc>/program/<i>…`), a timeline
  `<timeline>/<track>/<clip>`, a machine its inputs, states, transitions and bindings, a rig its bones, slots, skins,
  constraints and clips. Properties are typed; `set`, `insert`, `remove` and `move` change them by node address or by
  file and JSON pointer; `document.edit` takes several as one change.
- **Edits.** Each is spliced into the text at its pointer and the document read whole before it is written, so a
  change and its inverse leave the file byte for byte as it was. It says what it changed and the request that takes it
  back. A window turns on `write_behind`: writes go off its thread, in order, and `flush` waits for the disk.
- **Views.** Time, preview, `at` (the object that drew a pixel and the steps moving it), bounds, diff against another
  state and the files a document names.
- **History.** `DocumentSources` is a directory's documents as `meng::agent::Sources`: state is every object's drawn
  state at sixteen moments, and three-way merges go by object, node and step id with conflicts at their node.

A project's modules may export a document too (`src/shots/walk.ts#walk`): the same operations change it where the value
is written, and the answer names every other value that changed with it. A property code computes offers no write.

## How it runs

`Studio::open` makes the objects in an Engine of its own and the steps a Program, then operates it through
`hanim.control` (prepare, play, pause, seek), each call admitted by `meng.agent.control`. Any moment may be asked for
in any order and gives the same numbers and pixels. Frames are drawn by `hanim.render.vector` into mrender's CPU
raster; `Studio::draw` draws the same on a device (`mrender.film`), held to the reference by
[world_device_test](../apps/hanim/tests/world_device_test.cpp) and
[light_device_test](../apps/hanim/tests/light_device_test.cpp). The package is separate because its dependencies
(JSON, image encoding, the CPU raster) are a tool's, not the engine's.

[Examples](../apps/hanim/examples/README.md) are kept valid and moving by [studio_test](../apps/hanim/tests/studio_test.cpp);
tests: `mcpp test -p sunrisepeak.hanim.studio`.
