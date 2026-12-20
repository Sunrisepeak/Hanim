// The timeline's operations (convergence plan §10.3): what an Agent does with
// the timeline every editor shares (hanim.timeline; its JSON,
// *.timeline.xdef.json) through the `hanim` command — the subject
// `timeline` behind the tool kernel's entries (`hanim timeline.check
// --file F`, `hanim mcp`; records out, exit 0 done, 1 refused or failed
// with why). ops-gen makes the catalog (src/timeline/catalog/catalog.cppm), the
// listing (timeline.ops.json) and the reference (timeline.ops.md); effects are
// openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "timeline",
  module: "hanim.timeline.tool",
  namespace: "hanim::timeline::tool",
  doc: "Check timelines, read what plays at a moment, make the usual edits and take them back. Each operation is `hanim` by its name (`hanim timeline.check --file F`), or a tool of `hanim mcp`: a line of record each, exit 0 done, 1 refused or failed with why and the ways out, 2 arguments that make no request. Playing a timeline (pictures, sound) is its players': the promo video's renderer, the mixer; a game's agent player has its own catalog (breakout's), and the cellular workspace is the Inspector's.",
  generated: "src/timeline/catalog",
  operations: [
    {
      name: "timeline.check",
      effect: "read",
      summary: "The timeline (rate, size, tracks and clips, markers, length), or every problem at its line and column",
      params: [{ name: "file", type: "path", doc: "a *.timeline.xdef.json (what a .timeline.xdef.ts evaluates to: xdef snapshot)" }],
      result: "json",
    },
    {
      name: "timeline.at",
      effect: "read",
      summary: "What plays at a moment: each clip, where in its source, at what level",
      params: [{ name: "file", type: "path" }, { name: "time", type: "string", doc: "90f, 1.5s, 250ms or 123fl" }],
      result: "json",
    },
    {
      name: "timeline.edit",
      effect: "reversible",
      summary: "Split, trim, move, remove or ripple-remove a clip; the file written as the edit leaves it (or only said, with dry_run)",
      params: [
        { name: "file", type: "path" },
        { name: "edit", type: "string", doc: "split, trim, move, remove or ripple-remove", values: ["split", "trim", "move", "remove", "ripple-remove"] },
        { name: "track", type: "integer", doc: "the track's index (0: the first)" },
        { name: "clip", type: "integer", doc: "the clip's index on its track" },
        { name: "at", type: "string", doc: "split: where; trim: the new start; move: the new start", optional: true },
        { name: "length", type: "string", doc: "trim: the new length", optional: true },
        { name: "at_seconds", type: "number", doc: "`at` as seconds (what an editor's field writes)", optional: true },
        { name: "length_seconds", type: "number", doc: "`length` as seconds", optional: true },
        { name: "to_track", type: "integer", doc: "move: another track of its kind", optional: true },
        { name: "dry_run", type: "bool", doc: "only say what it would leave", optional: true },
      ],
      result: "json",
      undo: "timeline.undo",
    },
    {
      name: "timeline.undo",
      effect: "reversible",
      summary: "Take back the last edit this command made to the file (its text before it restored exactly; the last 64 kept)",
      params: [{ name: "file", type: "path" }],
      result: "json",
      undo: "make the edit again (timeline.edit)",
    },
    {
      name: "timeline.restore",
      effect: "reversible",
      summary: "Put a timeline's text back as it was before an edit, only while the file is still what that edit left: how an edit is taken back for whoever made it (the session's `undo`)",
      params: [
        { name: "file", type: "path" },
        { name: "text", type: "string", doc: "the text before the edit" },
        { name: "left", type: "string", doc: "the hash of the text the edit left (16 hexadecimal digits): refused when the file is no longer that" },
      ],
      result: "json",
      undo: "the edit again",
    },
  ],
  tasks: [
    {
      name: "cut-a-clip",
      summary: "See what plays, try a split, then make it (timeline.undo takes it back)",
      doc: "Ask before changing: `timeline.at` a moment says what plays there, and `timeline.edit` with `dry_run` says what an edit would leave. Edit with `split` (a clip at a moment), `trim` (new start and length, its source staying under the same time), `move` (on its track or another of its kind), `remove`, or `ripple-remove` (later clips moved back by its length). An edit that cannot be made is refused whole: the file stays as it was. After every edit `timeline.check` is clean, and `timeline.at` the moments the task names says what the task asked; keep the edits and their answers as the record.",
      steps: [
        { op: "timeline.at", file: "short.timeline.xdef.json", time: "1s" },
        { op: "timeline.edit", file: "short.timeline.xdef.json", edit: "split", track: 0, clip: 0, at: "15f", dry_run: true },
        { op: "timeline.edit", file: "short.timeline.xdef.json", edit: "split", track: 0, clip: 0, at: "15f" },
      ],
    },
    {
      name: "check-a-timeline",
      summary: "Read the tracks, clips, markers and length, or every problem found",
      doc: "`timeline.check` answers the tracks and clips, the markers and the length, or every problem at its line and column with the nearest right word. A file is fixed until it checks clean before it is edited. Times are exact: `90f` (frames at the timeline's rate), `1.5s`, `250ms`, `123fl` (flicks); a frame is never a rounding.",
      steps: [
        { op: "timeline.check", file: "short.timeline.xdef.json" },
      ],
    },
    {
      name: "take-an-edit-back",
      summary: "Make an edit and take it back to the file's exact bytes",
      doc: "`timeline.undo` gives back the file's text before the last edit, exactly: the very bytes the file had, which a hash before and after confirms.",
      steps: [
        { op: "timeline.edit", file: "short.timeline.xdef.json", edit: "split", track: 0, clip: 0, at: "15f" },
        { op: "timeline.undo", file: "short.timeline.xdef.json" },
      ],
    },
  ],
});
