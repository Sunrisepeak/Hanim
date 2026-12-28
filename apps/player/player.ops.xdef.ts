// The player's operations (HX5): what a page, or an agent on it, does with hanim's animations in a browser — open a
// document, play it, seek it, write a machine's inputs. ops-gen makes the catalog (src/catalog/catalog.cppm), the
// listing and the reference, and with --js the page's interface: player.ops.js (`bind(call)`: a method an operation)
// and its declarations, which js/index.js gives as `hanim.player`.
import { defineOps } from "mlibs/define";

const player = { name: "player", type: "integer", doc: "which player: the number `player.open` answered" } as const;

// The tasks' documents, small enough to read: a ball that crosses its stage; a lamp of two states over two of them.
const lit = (fill: string) => ({ version: 1, size: [40, 40], objects: [{ id: "lamp", shape: { circle: 15 }, fill, at: [20, 20] }], program: { do: "wait", duration: 1 } });
const lamp = {
  $format: "machine@1",
  machine: {
    sources: ["off", "on"],
    inputs: [{ name: "lit", type: "boolean" }, { name: "blink", type: "trigger" }],
    states: [{ name: "dark", play: { source: "off" } }, { name: "bright", play: { source: "on" } }],
    initial: "dark",
    transitions: [
      { from: "dark", to: "bright", when: { input: "lit", is: true }, fade: 0.2 },
      { from: "bright", to: "dark", when: { input: "blink", fired: true }, fade: 0 },
    ],
  },
};

export default defineOps({
  product: "player",
  module: "hanim.player",
  namespace: "hanim::player",
  doc: "Play hanim's animations: open a document (`animation@1`: a program over time; a Lottie animation; `machine@1`: states that play either, moved by inputs), play, pause and seek it, write a machine's inputs, and read where it is. Every moment is a function of the document, its inputs and the time: sought again it is the same, to the pixel. Time is the page's clock, which it tells as it draws.",
  generated: "src/catalog",
  operations: [
    {
      name: "player.open",
      effect: "reversible",
      summary: "Open an animation, a Lottie animation or a state machine, held at its start: its number, its size, how long it plays, its markers, its inputs, what of a Lottie file is not drawn; or every problem in the document, each at its JSON pointer",
      params: [
        { name: "document", type: "json", doc: "the document (an object, or its text): `animation@1`, `machine@1` or a Lottie animation" },
        { name: "sources", type: "json", doc: "a machine's: the document each of its `sources` plays, by name", optional: true },
      ],
      result: "json",
      cost: "bounded",
      undo: "player.close",
      examples: [
        {
          op: "player.open",
          document: { version: 1, size: [200, 100], objects: [{ id: "ball", shape: { circle: 10 }, fill: "#ff8800", at: [20, 50] }], program: { do: "move_to", object: "ball", to: [180, 50], duration: 1 } },
        },
      ],
      keywords: "load animation machine lottie document start",
    },
    { name: "player.close", effect: "reversible", summary: "Close a player: its number answers nothing after", params: [player], result: "none", undo: "player.open with its document", examples: [{ op: "player.close", player: 1 }] },
    {
      name: "player.play",
      effect: "reversible",
      summary: "Play on from where it is, at a speed; at its end, from its start",
      params: [player, { name: "speed", type: "number", doc: "times its own pace, more than 0 (none: as it was, 1 at first)", optional: true }],
      result: "json",
      undo: "player.pause",
      examples: [{ op: "player.play", player: 1, speed: 2 }],
      keywords: "run resume rate",
    },
    { name: "player.pause", effect: "reversible", summary: "Hold it where it is", params: [player], result: "json", undo: "player.play", examples: [{ op: "player.pause", player: 1 }], keywords: "stop hold" },
    {
      name: "player.seek",
      effect: "reversible",
      summary: "Go to a moment, played or not yet, and play or stay held as before; a machine is there as its inputs up to then leave it",
      params: [player, { name: "time", type: "number", doc: "seconds from its start" }],
      result: "json",
      undo: "player.seek to the time before",
      examples: [{ op: "player.seek", player: 1, time: 0.5 }],
      keywords: "scrub time go",
    },
    {
      name: "player.set",
      effect: "reversible",
      summary: "Write a machine's input at this moment: its transitions follow",
      params: [player, { name: "input", type: "string", doc: "the input's name" }, { name: "value", type: "json", doc: "true or false, a number, or one of an enumerated input's names" }],
      result: "json",
      undo: "player.set with the answer's `before`",
      examples: [{ op: "player.set", player: 1, input: "lit", value: true }],
      keywords: "input hover boolean number state",
    },
    {
      name: "player.fire",
      effect: "reversible",
      summary: "Fire a machine's trigger at this moment",
      params: [player, { name: "input", type: "string", doc: "the trigger's name" }],
      result: "json",
      undo: "player.seek to the moment before",
      examples: [{ op: "player.fire", player: 1, input: "blink" }],
      keywords: "trigger press click",
    },
    {
      name: "player.state",
      effect: "read",
      summary: "Where a player is: its time, whether it plays or has ended, and a machine's active states, inputs, bound values and what it plays",
      params: [player],
      result: "json",
      examples: [{ op: "player.state", player: 1 }],
      keywords: "time active inputs bindings",
    },
  ],
  tasks: [
    {
      name: "play-an-animation",
      summary: "Open a document, play it and look at a moment",
      doc: "`player.open` answers the player's number, which every other operation takes (`$last` reads it from the answer before). A document with problems opens nothing: each is said at its JSON pointer. Playing takes the page's clock; a seek goes to a moment exactly, whatever played before.",
      steps: [
        {
          op: "player.open",
          document: { version: 1, size: [200, 100], objects: [{ id: "ball", shape: { circle: 10 }, fill: "#ff8800", at: [20, 50] }], program: { do: "move_to", object: "ball", to: [180, 50], duration: 1 } },
        },
        { op: "player.play", player: { $last: "/player" } },
        { op: "player.pause", player: { $last: "/player" } },
        { op: "player.seek", player: { $last: "/player" }, time: 0.5 },
        { op: "player.state", player: { $last: "/player" } },
      ],
    },
    {
      name: "move-a-machine",
      summary: "Open a state machine, write its inputs and see which state it is in",
      doc: "A machine's `sources` name what its states play: each is given with it, a document each. A boolean, a number or a choice is written with `player.set`, a trigger fired with `player.fire`; the answer has the active states, the inputs and what plays with its weight. A seek back goes to the state the inputs up to then had left.",
      steps: [
        { op: "player.open", document: lamp, sources: { off: lit("#333333"), on: lit("#ffdd66") } },
        { op: "player.set", player: { $last: "/player" }, input: "lit", value: true },
        { op: "player.fire", player: { $last: "/player" }, input: "blink" },
        { op: "player.close", player: { $last: "/player" } },
      ],
    },
  ],
});
