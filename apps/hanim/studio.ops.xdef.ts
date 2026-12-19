// hanim.studio's operations (convergence plan §10.3): animation documents
// checked, sampled and rendered without a GUI, through the `hanim` command
// (T0's entries: `hanim document.check --file F`, `hanim mcp`; records out, exit
// 0 done, 1 the document or the work failed with its problems). ops-gen
// makes the catalog (src/catalog/catalog.cppm, the subject `document`'s), the
// listing (studio.ops.json, for the MCP entry) and the reference (studio.ops.md); effects are openas's. Operating a host's Engine
// is hanim's own catalog (hanim.ops.xdef.ts).
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "studio",
  module: "hanim.studio",
  namespace: "hanim::studio",
  doc: "Check, sample, point into, vary and render hanim animation documents (<name>.animation.xdef.json) headless, as the `hanim` command by each operation's name (`hanim document.check --file FILE`) or a tool of `hanim mcp`: a line of record each, exit 0 done, 1 the document's problems, 2 arguments that make no request. Operating a running host's Engine is hanim's own catalog; authoring in code is hanim's C++ API.",
  generated: "src/catalog",
  operations: [
    {
      name: "document.check",
      effect: "read",
      summary: "The document's plan (duration, tracks, segments, markers, stage size) and the operations it took, or every problem at its JSON pointer (syntax at line and column)",
      params: [
        { name: "file", type: "path", doc: "a <name>.animation.xdef.json" },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "document.sample",
      effect: "read",
      summary: "Every object at given moments: drawn or not, position, scale, rotation, fill, group opacity and the bounds it covers",
      params: [
        { name: "file", type: "path" },
        { name: "at", type: "json", doc: "the moments in seconds, one --at each" },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "document.at",
      effect: "read",
      summary: "What governs a moment someone points at: the steps that run then (of one object, if given), innermost first — each one's JSON pointer, start, end, how far through it is, the objects it moves and its own JSON: what to change to change what is seen",
      params: [
        { name: "file", type: "path" },
        { name: "at", type: "number", doc: "the moment in seconds" },
        { name: "object", type: "string", doc: "only the steps that move this object", optional: true },
      ],
      result: "json",
      cost: "bounded",
    },
    {
      name: "document.vary",
      effect: "reversible",
      summary: "Alternatives a person picks from by looking: one value (at a JSON pointer) set several ways, every variant drawn at the same moments, a row each under the document as written — a sheet, each variant's document, and a report with each one's duration, frame hashes or problems",
      params: [
        { name: "file", type: "path" },
        { name: "set", type: "string", doc: "the JSON pointer of the value to vary (a key the step lacks is added)" },
        { name: "value", type: "json", doc: "each value, as JSON, one --value each (15 at most)" },
        { name: "out", type: "path", doc: "the prefix of the files written" },
        { name: "frames", type: "integer", doc: "evenly spaced over the longest variant (8 by default)", optional: true },
        { name: "at", type: "json", doc: "given moments instead", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the written files",
    },
    {
      name: "document.render",
      effect: "reversible",
      summary: "The stage drawn at evenly spaced or given moments: PNG frames (and SVG), a strip of them, an optional animated WebP and a report with each frame's pixel hash and objects",
      params: [
        { name: "file", type: "path" },
        { name: "out", type: "path", doc: "the prefix of the files written" },
        { name: "frames", type: "integer", doc: "1 … 240 evenly spaced (9 by default)", optional: true },
        { name: "at", type: "json", doc: "given moments instead", optional: true },
        { name: "webp", type: "integer", doc: "frames a second of an animated WebP", optional: true },
        { name: "svg", type: "bool", doc: "each frame as SVG too (vectors at any size; what SVG cannot say kept as pixels, counted per frame)", optional: true },
      ],
      result: "json",
      cost: "heavy",
      undo: "delete the written files",
    },
  ],
  tasks: [
    {
      name: "check-and-look",
      summary: "Check a document, then look at five of its frames",
      doc: "Start from an example close to the task: twenty, each composed from hanim's recipe library (`studio/examples/README.md`). Write `<name>.animation.xdef.json`: the stage, and objects each with a stable id, a shape (`rect`, `circle`, `ellipse`, `polygon`, `star`, or SVG `path` data), a fill or a stroke and where it stands. The program is steps: the recipes (entrances, exits, cues, idle loops, moves) for the common motions, `move_to`, `scale_to`, `morph` and the like with an ease or a spring for the rest, composed in `sequence`, `parallel`, `stagger` and `loop`. Put a `marker` at each moment the task names. `document.check` answers the plan, or every problem at its JSON pointer: fix them all, then check again; a composition hanim refuses (two recipes with effects on one object at once) is said there too. `document.render` with `frames` (8 is a good strip) gives the frames, a strip of them and a report with each frame's pixel hash: look at the whole course, not only its ends, as entrances appear only when they begin and later objects draw over earlier ones in the document's order. With `svg` each frame is written as SVG too: vectors at any size, to read exact positions, paths and colours rather than estimate them from pixels, and a frame's `islands` counts what had to stay pixels (none in the examples). The strip shows the motion asked for; keep the document, its samples and its strip's frame hashes as the record.",
      steps: [
        { op: "document.check", file: "studio/examples/bounce.animation.xdef.json" },
        { op: "document.render", file: "studio/examples/bounce.animation.xdef.json", out: "bounce", frames: 5 },
      ],
    },
    {
      name: "sample-the-moments",
      summary: "Read every object's numbers at the moments that matter and between them",
      doc: "`document.sample` at the markers and between them gives positions, scales, rotations, fills, opacity and bounds: the numbers to hold against the task (where things end, how high, when, how many times). Every object stays where the task allows: compare the bounds at many moments against the stage.",
      steps: [
        { op: "document.sample", file: "studio/examples/bounce.animation.xdef.json", at: [0.6, 1.2, 1.8] },
      ],
    },
    {
      name: "find-the-step-at-a-moment",
      summary: "Name the steps that govern a moment the person points at",
      doc: "When the person points at a moment (and an object), such as \"here it is too slow\" or \"this bounce is too high\", `document.at` names the steps that govern it, innermost first. Change the innermost one's numbers at its JSON pointer, not a guess at which step it is; check, sample and render again, and show the person the same moment before and after.",
      steps: [
        { op: "document.at", file: "studio/examples/bounce.animation.xdef.json", at: 0.5, object: "ball" },
      ],
    },
    {
      name: "try-values-side-by-side",
      summary: "Draw one value set several ways, a row each, for the person to choose from",
      doc: "When the right value is a matter of taste (how high, how long, which ease), it is not picked for the person: `document.vary` draws each beside the document as written, a row each at the same moments. Show them the sheet, and apply the row they choose (its document is written beside it).",
      steps: [
        { op: "document.vary", file: "studio/examples/bounce.animation.xdef.json", set: "/program/items/0/duration", value: [0.8, 1.2, 1.6], out: "bounce-duration" },
      ],
    },
  ],
});
