# hanim, the command

The `hanim` command (package `sunrisepeak.hanim.studio`): animation as a document an Agent or a person writes, checked, sampled and rendered without a GUI (subject `document`, module `hanim.studio`), and the timeline every editor shares checked, read at a moment, edited and an edit taken back (subject `timeline`, module `hanim.timeline.tool`; [the timeline in depth](../../docs/timeline.md)).

```sh
hanim document.check  --file examples/bounce.animation.xdef.json                   # the plan: duration, tracks, markers — or every problem
hanim document.sample --file examples/bounce.animation.xdef.json --at 0.5 --at 2   # where each object is, its scale, rotation, fill and bounds
hanim document.at     --file examples/bounce.animation.xdef.json --at 1.9 --object star
                                                                   # the steps that govern that moment: JSON pointers, timing, JSON
hanim document.vary   --file examples/bounce.animation.xdef.json --set /program/items/0/bounces --value 0 --value 4 --out /tmp/bounce
                                                                   # each variant a row at the same moments: /tmp/bounce.variants.png
hanim document.render --file examples/bounce.animation.xdef.json --out /tmp/bounce --frames 16 --webp 30
                                                                   # /tmp/bounce-000.png …, .strip.png, .webp, .report.xdef.json
```

Its operations are two catalogs: the documents' ([`studio.ops.xdef.ts`](studio.ops.xdef.ts), listed in [`src/catalog`](src/catalog); how an Agent authors with it is its tasks, [studio.ops.md](src/catalog/studio.ops.md)) and the timelines' ([`timeline.ops.xdef.ts`](timeline.ops.xdef.ts), [timeline.ops.md](src/timeline/catalog/timeline.ops.md)). The command is the subjects `document` and `timeline` behind the tool kernel's entries (meng.agent:host): every answer is records, a line each, the data first and the result last; exit 0 done, 1 the document or the work failed (its problems listed, with the ways out), 2 arguments that make no request. `hanim mcp` offers the same operations to an MCP client.

## The document (`<name>.animation.xdef.json`, version 1)

- `size` `[w, h]` and `background` `"#rrggbb"`: the stage.
- `objects`: each an `id` (lowercase, digits, `-`, `_`), a `shape` — `{"rect": {"size": [w, h], "radius": r}}` (or `{"rect": [w, h]}`), `{"circle": r}`, `{"ellipse": [rx, ry]}`, `{"polygon": [[x, y], …]}`, `{"star": {"points": 5, "outer": r, "inner": r}}`, `{"path": "M0 30 C-42 6 … Z"}` (SVG path data, arcs included, several contours for holes), about its origin — a `fill` and/or a `stroke` (`{"color", "width"}`), where it stands (`at`), `rotation` (degrees), `scale` (a factor or `[x, y]`). `hidden`: drawn only while it moves (a morph's target).
- `program`: one step. `{"do": …}` is one of
  - `sequence`, `parallel` (`items`), `stagger` (`items`, `step` seconds), `wait` (`duration`), `loop` (`item`, `count`, `alternate`), `marker` (`name`);
  - `move_to` / `move_by` (`to` / `by` `[x, y]`), `rotate_to` / `rotate_by` (`degrees`), `scale_to` / `scale_by` (`to` / `by`), `fill_to` (`color`), `fade_to` (`opacity`), `morph` (`into` another object's shape) — each with `duration` (default 0.5 s) and `ease` (`"in_out_cubic"` default, `"out_back"`, `"cubic-bezier(.2, 0, 0, 1)"`, `"steps(4, jump-end)"` …) or a `spring` (`stiffness`, `damping`, `mass`: as long as it takes to settle);
  - `drop` (`by` `[x, y]`, `duration`, `bounces`, `restitution`, `squash`, `stretch`): falls, bounces lower each time, squashes as it lands;
  - `pulse` (`scale`), `shake` (`amplitude` `[x, y]`), `wobble` (`degrees`);
  - hanim's recipe library, each with `object`, `duration`, `ease` and its one parameter: entrances `fade_in`, `rise_in` / `sink_in` (`distance`), `slide_in` (`from` `[x, y]`), `settle_in` (`scale`), `pop_in`, `zoom_in`, `spin_in` (`degrees`), `unfold_in`, `write_in` (a stroked object drawn along), `drop_in` (`height`); exits `fade_out`, `rise_out` / `sink_out` (`distance`), `slide_out` (`to`), `settle_out` (`scale`), `pop_out`, `zoom_out`, `spin_out` (`degrees`), `fold_out`, `unwrite`; cues `bounce` (`height`), `flash` (`times`), `heartbeat` (`scale`), `rubber_band`, `swing` (`degrees`), `tada`, `nudge` (`by`); idle loops `bob` (`amplitude`), `breathe` (`scale`), `spin`, `sway` (`degrees`), `orbit` (`radius`), `blink` — each with `period` and `count` (1 by default); moves `arc_to` (`to`, `bend`), `swap` (`with` another object, `by` the way from one to the other, `bend`), `reorder` (`objects`, `by` an offset each, `step`).

A sample says each object's `opacity` (a recipe's fade) beside its fill. `read` checks the whole document and reports every problem at its JSON pointer (`/program/items/2/ease: …`), or a syntax error at its line and column. Objects that do not move stand still behind those that do.

**Examples to take away**: [twenty documents](examples/README.md) — a loader, a toast, a success check, a like, a badge, an error shake, a card shuffle, a menu, a page transition, confetti, a logo reveal … — each composed from the recipe library, each kept valid and moving by the tests.

An object whose first step is an entrance is not on the stage before that entrance begins; objects are drawn in the document's order (its z order) whatever the program's order.

## As a design's sources

`DocumentSources` (`:sources`, D-160's L0, D-204) is a directory's animation documents as `meng::agent::Sources`, so Live Design's history and a workspace hold them beside another domain's (meng composes them with the interface's view documents).

- An edit is read and opened whole before anything is written.
- Documents may be added and removed.
- Its state is what the documents do: each one sampled at sixteen moments, every object's drawn state hashed.

It keeps the design adapter's contract (meng.agent.sources@1, `tests/sources_test.cpp`).

## How it runs

`Studio::open` makes the objects in an Engine of its own and the steps a hanim Program, then operates it through `hanim.control` — `animation.prepare`, `animation.play`, `animation.pause`, `animation.seek` — each call admitted by `meng.agent.control` and listed in the answer. Any moment can be asked for in any order and gives the same numbers and the same pixels. Frames are drawn by `hanim.render.vector` into mrender's CPU raster.

Tests (`mcpp test -p sunrisepeak.hanim.studio`): the example's whole course sampled (the fall, two bounces lower each time, the landing, the travel, the star's spring overshooting and settling, the morph into the box); frames differing through the course and repeating exactly; every kind of problem reported where it is.

Its own package because its dependencies (JSON, image encoding, the CPU raster) are a tool's, not hanim's.
