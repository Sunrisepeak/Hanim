# Features

The signature features are in the [README](../README.md); these are the rest, with their labels and evidence.

| Feature | Label | Evidence |
|---|---|---|
| **A recipe library**: entrances, exits, cues, idle loops and moves, each sampled through its course; what draws itself takes a pose by name (`Recipe::named("write_in")`) | stable | [recipes.md](recipes.md), [cue_test](../tests/core/cue_test.cpp) |
| **Shapes that keep their corners**: a morph pairs the outlines' features by the least work, so a corner goes to a corner; what goes leaves first, what comes arrives last | stable | [shape_pair_test](../tests/core/shape_pair_test.cpp) |
| **Motion blur by sampling the exposure**: a shutter (angle, phase, softness, samples) gives a frame's instants and weights, added by `mrender.effect`'s accumulation; the same bits in any order, one sample when a frame cannot pay for more | preview | [shutter_test](../tests/core/shutter_test.cpp), [shutter_blur_test](../apps/hanim/tests/shutter_blur_test.cpp) |
| **Particles seen at any moment**: an emitter gives the particles alive at a time from that time alone; what carries matter is the simulation's | preview | [emitter_test](../tests/core/emitter_test.cpp) |
| **Marker tracks and beats**: typed markers with a strength; steps aligned to, following or held for them; `on_beats` pulses on each beat | preview | [markers_test](../tests/timeline/markers_test.cpp), [beats_test](../tests/program/beats_test.cpp) |
| **A first cut from what was done**: the record of a work session becomes a timeline with a two-way time map; the same record, the same bytes | preview | [direct_test](../tests/timeline/direct_test.cpp) |
| **A film's speed chosen after**: cuts as made, as shown or evenly; a speed curve inside a clip, its source time the exact integral | preview | [tracks_test](../tests/timeline/tracks_test.cpp), [direct_test](../tests/timeline/direct_test.cpp) |
| **Lit by what is in it**: a glowing object lights type, shapes, meshes, points and air; a frame says what lit a pixel | preview | [light_test](../apps/hanim/tests/light_test.cpp) |
| **A pointer that goes as a hand does**: `Travel` is the least-jerk way, bowed, timed by Fitts's law, taken over with its place and speed | preview | [travel_test](../tests/core/travel_test.cpp) |
| **Shapes made of others, live**: unite, cut, intersect and exclude on the curves themselves, at every moment | preview | [document_test](../modules/document/tests/document_test.cpp), [example](../apps/hanim/examples/live-shapes.animation.xdef.json) |
| **Lottie and SVG in and out**: files become editable objects, a document becomes a Lottie file; what is not supported is refused at its place | preview | [lottie_test](../modules/visual/tests/visual/lottie_test.cpp), [svg_test](../modules/visual/tests/visual/svg_test.cpp) |
| **Figures in the plane**: bones, weighted meshes, reaches and springs, posed at any time and edited by operations | preview | [rig_tool_test](../apps/hanim/tests/rig_tool_test.cpp), [rig.md](rig.md) |
| **Formulas that change term by term**: a formula's parts are objects; only what differs moves | experimental | [formula_test](../modules/math/tests/formula_test.cpp) |
| **3D on the same timeline**: node transforms, materials and morph weights as channels; a pixel names the part that put it there | experimental | [scene_test](../modules/scene/tests/scene_test.cpp) |

## Morph shots

Sampled through their course by the studio's [signature_test](../apps/hanim/tests/signature_test.cpp), the GPU frames within the vector suite's tolerance of
the CPU reference's; the strips are the CPU frames.

| Shot | Frames |
|---|---|
| "一" becomes "二": the second bar grows out of the first | ![one to two](../media/signature/one-to-two.strip.png) |
| A stretch of the outline runs round "一" | ![trace](../media/signature/trace.strip.png) |
| The crossbar of an "H" pulled down and let go on a spring | ![crossbar](../media/signature/crossbar.strip.png) |
| A ball dropped, squashed at each landing | ![drop](../media/signature/drop.strip.png) |
