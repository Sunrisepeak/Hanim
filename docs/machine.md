# Animation state machines

`hanim.machine` (feature `machine`) is a statechart whose states play what hanim plays. The chart is `mlibs.statechart`'s: hierarchical and parallel states, typed inputs (booleans, numbers, triggers), events, conditions and dwells, with SCXML's order of exits and entries. A state names a source by number (a program, a recipe, a clip, another machine: the host resolves it), a speed, and a length that loops or holds at its end. A transition hands its layer to the next state by an eased crossfade.

## A function of the input timeline

A machine is written to at instants (`set`, `fire`, `send`, and `apply`: a batch of inputs with an optional event, one step and the steps after it, kept as one change) and advanced in time. Dwells are taken at their own instants, not at the frame that passes them. Its state at any instant is a function of the writes before it: `seek` reaches any kept instant, earlier or later, and gives the same bits as playing to it (marks every 32 writes, the statechart's recording between them). Played twice, a trial gives the same digest frame by frame (`tests/machine/machine_test.cpp`).

## Layers and crossfades

Each layer is a compound state (the chart's root when none is named) that crossfades its active child. The layers follow the run's effects: a child of a layer's state that a step enters adds an entry `(state, at, fade, ease)` to that layer, handed over by the step's transition whose domain holds it; a layer whose state a step exits and does not enter again is emptied. The statechart says what is exited and entered; the machine does not derive the entry set again, and an internal transition, which exits and enters nothing, leaves the layers alone. The weight of entry k is

  w_k · Π_{j>k} (1 − w_j),  w_j = ease((t − at_j) / fade_j),

so the weights sum to one, an interrupted fade blends on from the mix as it was (continuous in value, and in rate where the ease starts flat), and the whole is a function of the entries' instants and t. A state passed through in no time — a chain of transitions in one instant — leaves no entry: it showed nothing. A layer keeps at most eight entries; when a ninth comes, the one that shows least at that instant goes, its weight to the one before it (the first's, to the next).

## Bindings

A binding maps an input to a named property at each safe point: as it is, by a range (clamped or extended), or by a range through an ease. Bound both ways, a change to the property writes the input back through the map's inverse; a range always has one, a curve only when its ease is monotone (found by bisection), otherwise the binding is refused when the machine starts.

## Documents (`machine@1`)

A machine is data: `{ "$format": "machine@1", "machine": { … } }`, written by `defineMachine` from `"hanim/define"` or as JSON (`*.machine.xdef.json`). The section is `mlibs.statechart`'s chart (`inputs`, `events`, `states`, `initial`, `transitions`; a transition's `when` structured or as text, `"hovered && speed > 2"`) with hanim's keys beside it:

| Key | Where | Meaning |
|---|---|---|
| `sources` | machine | the names states play, in the order a host counts them; from the plays when absent |
| `play` | state | `{ source, speed, length, loop }` |
| `at` | state | `[x, y]`: where a designer draws it (no meaning to the machine) |
| `fade`, `ease` | transition | its crossfade; the machine's `blend` when absent |
| `layers`, `blend` | machine | compound states that crossfade; the default crossfade |
| `bindings` | machine | `{ property, input, map: { from, to, ease, clamp }, both_ways }` |
| `trial`, `length` | machine | writes at seconds (`set` with `value`, `fire`, `send`) to try it by; its course |

`hanim::machine::read` reports each problem as `machine.format` at its JSON pointer, line and column, with the keys a place takes. `tried(file, t)` plays the trial to `t`; `spans(file)` gives when each state is active over the trial, from the instants its transitions are taken at.

## The subject `machine`

The `hanim` command serves machines as the subject `machine` (`apps/hanim/machine.ops.xdef.ts`): `machine.check`, `machine.at` (the active states, each source's place and weight, the inputs, the bound properties at a moment of the trial), and `machine.set`, `insert`, `remove`, `move` at a JSON pointer or a designed node, every edit read whole before it is written. Over a directory it is a designed subject (meng.agent.design@1): inputs, nested states, transitions, bindings and the trial are nodes with typed properties; a machine's time is its trial's, a span each time a state is active. The design service's suite holds it (`apps/hanim/tests/machine_tool_test.cpp`), and Meng Studio's generic editor opens it through hanim's domain plugin. `machine.check` gives each state its `at` and length, each transition what takes it (`taken`: its event, condition and wait) and its fade, what Meng Studio's state machine designer (`modules/plugins/machine`) draws.

## Beside Rive

Rive's light switch (its runtime's own example: a boolean, two animation states, 200 ms transitions), 1000 of them, each turned over every 30th frame and advanced a 60 Hz frame: hanim's machine in WebAssembly takes 0.055 ms and Rive's lite WebAssembly runtime 0.735 ms in the same node (means over 15 alternating rounds, 2026-12-21), its WebAssembly level with Rive's (851,233 against 939,774 bytes). The two agree on every place to Rive's single precision, Rive a frame later (it takes an input at the advance after it is written); hanim's places are one digest natively and on the Web and are sought to any earlier instant, Rive's state machine cannot be sought. The method and every number: the system's benchmarks, `bench/competitors` (its section on state machines).
