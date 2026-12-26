# hanim, the command

The `hanim` command (package `sunrisepeak.hanim.studio`): animation as a document that an agent or a person writes, checked, sampled, rendered and edited without a GUI.

```sh
hanim document.check  --file examples/bounce.animation.xdef.json        # duration, tracks, markers, or every problem
hanim document.sample --file examples/bounce.animation.xdef.json --at 0.5
hanim document.render --file examples/bounce.animation.xdef.json --out /tmp/bounce --to webp --fps 30
hanim machine.at      --file examples/button.machine.xdef.json --time 0.6
hanim rig.at          --file examples/arm.rig.xdef.json --clip wave --time 0.5
```

| Subject | What it does | In depth |
|---|---|---|
| `document` | Animation documents, checked, sampled, rendered, exported and edited | [documents](../../docs/documents.md) |
| `timeline` | The shared timeline: read at a moment, edited and taken back | [timeline](../../docs/timeline.md) |
| `machine` | Animation state machines: tried at a moment of their trial and edited | [machine](../../docs/machine.md) |
| `rig` | Two-dimensional rigs: posed, drawn, edited and painted | [rig](../../docs/rig.md) |

Each subject has a catalog (`*.ops.xdef.ts`) and a task guide: [studio](src/catalog/studio.ops.md), [timeline](src/timeline/catalog/timeline.ops.md), [machine](src/machine/catalog/machine.ops.md), [rig](src/rig/catalog/rig.ops.md). The command line and MCP tools come from them (`hanim mcp`): records, a line each; exit 0 done, 1 the document or the work failed with the ways out, 2 no request.

- **Designed subjects.** Given a directory, `Documents`, `Timelines`, `Machines` and `Rigs` give nodes with typed properties that a generic editor reads; every edit says what it changed and is taken back byte for byte ([docs/studio.md](../../docs/studio.md)).
- **Documents from code.** A project's module may export a document (`src/film.ts#opening`); the operations change it where the value is written.
- **Examples.** [Documents to copy](examples/README.md), kept valid and moving by the tests; a film made of them: [One Dot](https://github.com/meng-engine/mstudio/tree/main/examples/one-dot).

A package of its own because its dependencies (JSON, image encoding, the CPU raster) are a tool's, not the engine's. It does not play in a page: [hanim.player](../player) does.

`mcpp test -p sunrisepeak.hanim.studio`
