// The machines' operations (HX6): what an Agent does with hanim's animation state machines (hanim.machine; their
// JSON, *.machine.xdef.json, kind machine@1) through the `hanim` command — the subject `machine` behind the tool
// kernel's entries (`hanim machine.check --file F`, `hanim mcp`; records out, exit 0 done, 1 refused or failed with
// why). Over a directory it is a designed subject (meng.agent.design@1). ops-gen makes the catalog
// (src/machine/catalog/catalog.cppm), the listing (machine.ops.json) and the reference (machine.ops.md); effects are
// openas's.
import { defineOps } from "mlibs/define";

export default defineOps({
  product: "machine",
  module: "hanim.machine.tool",
  namespace: "hanim::machine::tool",
  doc: "Check animation state machines, try one at a moment of its trial (what is active, what each layer plays and how much, the bound properties), and change one by a JSON pointer or a designed node's property: inputs, states and what they play, transitions and their fades, bindings, the trial. Each operation is `hanim` by its name (`hanim machine.check --file F`), or a tool of `hanim mcp`: a line of record each, exit 0 done, 1 refused or failed with why and the ways out, 2 arguments that make no request. A machine is a function of its inputs' timeline: the same trial gives the same answer at every moment, sought in any order.",
  generated: "src/machine/catalog",
  operations: [
    {
      name: "machine.check",
      effect: "read",
      summary: "The machine (its states as a tree, inputs, events, transitions, sources, layers, bindings, its trial's length), or its problem at its JSON pointer, line and column",
      params: [{ name: "file", type: "path", doc: "a <name>.machine.xdef.json (what a .machine.xdef.ts evaluates to: xdef snapshot)" }],
      result: "json",
    },
    {
      name: "machine.at",
      effect: "read",
      summary: "The machine at a moment of its trial: the active states, each source a layer plays (where in it, how much), the inputs' values, the bound properties",
      params: [
        { name: "file", type: "path", doc: "a <name>.machine.xdef.json" },
        { name: "time", type: "number", doc: "seconds into its trial" },
      ],
      result: "json",
      examples: [{ op: "machine.at", file: "button.machine.xdef.json", time: 0.6 }],
      keywords: "try play seek active weight crossfade",
    },
    {
      name: "machine.set",
      effect: "reversible",
      summary: "Set one value of a machine — by `file` and a JSON `pointer`, or by a designed subject's `node` and its `property` — the text changed there alone, the whole machine read before it is written; null takes an optional member out",
      params: [
        { name: "value", type: "json", doc: "the new value (null: an optional member taken out)" },
        { name: "file", type: "path", doc: "a <name>.machine.xdef.json (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the value's JSON pointer: /machine/transitions/0/fade (with `file`)", optional: true },
        { name: "node", type: "string", doc: "a node's address, as `tree` gives it (with `property`)", optional: true },
        { name: "property", type: "string", doc: "the property's name, as `props` gives it (with `node`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "machine.set with the answer's `before`",
      examples: [
        { op: "machine.set", file: "button.machine.xdef.json", pointer: "/machine/transitions/0/fade", value: 0.4 },
        { op: "machine.set", node: "button/transitions/0", property: "fade", value: 0.4 },
      ],
      keywords: "change edit fade ease play source transition state input",
    },
    {
      name: "machine.insert",
      effect: "reversible",
      summary: "Insert an input, a state, a transition, a binding or a write of the trial: a value into an array — by `file` and the array's `pointer`, or into a designed subject's `node` (`<m>/inputs`, `<m>/states` or a state, `<m>/transitions`, `<m>/bindings`, `<m>/trial`) — at `index` or at its end",
      params: [
        { name: "value", type: "json", doc: "what to insert (or `from`)", optional: true },
        { name: "from", type: "string", doc: "a node's address in the same document: a copy of it is put in, under a name of its own", optional: true },
        { name: "index", type: "integer", doc: "before which element (none: at the end)", optional: true },
        { name: "file", type: "path", doc: "a <name>.machine.xdef.json (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "the array's JSON pointer: /machine/transitions (with `file`)", optional: true },
        { name: "node", type: "string", doc: "the node it goes into", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "machine.remove of the answer's `pointer`",
      examples: [
        { op: "machine.insert", node: "button/transitions", value: { from: "pressed", to: "idle", when: { input: "hovered", is: false } } },
      ],
      keywords: "add new create state transition input binding",
    },
    {
      name: "machine.remove",
      effect: "reversible",
      summary: "Take out an input, a state, a transition, a binding, a write or an optional member — by `file` and `pointer`, or by a designed subject's `node`; refused when what is left does not read (a transition still naming the state)",
      params: [
        { name: "file", type: "path", doc: "a <name>.machine.xdef.json (with `pointer`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
        { name: "node", type: "string", doc: "its address, as `tree` gives it", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "machine.insert of the answer's `before` at its `pointer`",
      examples: [{ op: "machine.remove", node: "button/transitions/3" }],
      keywords: "delete",
    },
    {
      name: "machine.move",
      effect: "reversible",
      summary: "Move a state, a transition (its order is its priority), an input, a binding or a write: by `node` into the node `into` at `index`, or by `file` and `pointer` into the array `to` at `index`",
      params: [
        { name: "index", type: "integer", doc: "before which element of where it goes (as that array is before the move)" },
        { name: "file", type: "path", doc: "a <name>.machine.xdef.json (with `pointer` and `to`)", optional: true },
        { name: "pointer", type: "string", doc: "its JSON pointer (with `file`)", optional: true },
        { name: "to", type: "string", doc: "the array's JSON pointer (with `file`)", optional: true },
        { name: "node", type: "string", doc: "its address (with `into`)", optional: true },
        { name: "into", type: "string", doc: "the node it goes into (with `node`)", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "machine.move back to where it was",
      examples: [{ op: "machine.move", node: "button/transitions/2", into: "button/transitions", index: 0 }],
      keywords: "reorder priority",
    },
    {
      name: "machine.edit",
      effect: "reversible",
      summary: "Several changes of one machine as one: each a request of machine.set, .insert, .remove or .move, worked out on the text the ones before it left; the machine is read and written once, and taken back as one (a state renamed with what names it)",
      params: [{ name: "edits", type: "json", doc: "the changes in order, each as its own request" }],
      result: "json",
      cost: "bounded",
      undo: "machine.edit of each change's undo, the last first",
      examples: [
        {
          op: "machine.edit",
          edits: [
            { op: "machine.set", node: "button/states/pressed", property: "name", value: "held" },
            { op: "machine.set", node: "button/transitions/2", property: "to", value: "held" },
            { op: "machine.set", node: "button/transitions/3", property: "from", value: "held" },
          ],
        },
      ],
      keywords: "batch transaction several rename together",
    },
  ],
  tasks: [
    {
      name: "try-a-machine",
      summary: "Read a machine, then see it at moments of its trial: what is active and what plays, how much",
      doc: "`machine.check` answers the states (a tree), inputs, transitions and the trial's length, or the problem at its JSON pointer. `machine.at` a moment plays the trial to it: the active states, each source a layer plays with where in it and its weight (a crossfade's two sources sum to one), the inputs, the bound properties. Moments may be asked in any order: a machine is a function of its trial, so the same moment answers the same.",
      steps: [
        { op: "machine.check", file: "button.machine.xdef.json" },
        { op: "machine.at", file: "button.machine.xdef.json", time: 0.6 },
        { op: "machine.at", file: "button.machine.xdef.json", time: 1.3 },
      ],
    },
    {
      name: "retime-a-transition",
      summary: "Lengthen a transition's crossfade and see the moment it changes",
      doc: "A transition's `fade` is its crossfade's seconds and `ease` its curve. Set it (`machine.set`, by `file` and `pointer` or by `node` and `property`), then `machine.at` a moment inside the fade: the incoming source's weight is the ease of how far into the fade the moment is. The answer's `before` and the session's `undo` take it back to the file's exact bytes.",
      steps: [
        { op: "machine.set", file: "button.machine.xdef.json", pointer: "/machine/transitions/0/fade", value: 0.4 },
        { op: "machine.at", file: "button.machine.xdef.json", time: 0.6 },
      ],
    },
    {
      name: "add-a-transition",
      summary: "Add a transition and check the machine still reads",
      doc: "`machine.insert` into `/machine/transitions` (or the node `<m>/transitions`) at an index: earlier transitions win over later ones from the same state, so where it goes is its priority. A transition naming a state, an input or an event the machine has not is refused whole, the file as it was.",
      steps: [
        { op: "machine.insert", file: "button.machine.xdef.json", pointer: "/machine/transitions", value: { from: "pressed", to: "idle", when: { input: "hovered", is: false } } },
        { op: "machine.check", file: "button.machine.xdef.json" },
      ],
    },
  ],
});
