# hanim.math

Mathematical pictures as hanim objects (axes, number lines and planes, graphs, curves, vector fields, formulas), each a set of named parts the engine animates.

![A number plane with two graphs on it, y = 3 sin x · e^(−0.08x²) and tan x broken at its poles](media/graphs-on-a-plane.png)

```cpp
import hanim.math;
namespace math = hanim::math;

const math::Plane plane{.x = {-7, 7, 1}, .y = {-4, 4, 1}, .size = {640, 360}};
auto grid = *math::number_plane(plane);
auto wave = *math::function_graph(plane, [](double x) { return std::sin(x); });   // within ¼ px of the curve
```

`axes`, `number_line`, `number_plane`, `function_graph`, `parametric_curve`, `vector_field` and `typeset` (formulas laid out by mlibs.text, turned into each other by structure). The parts and the formula operations: [docs/math.md](../../docs/math.md).

Manim's `TransformMatchingTex` matches by strings the author groups; here the tree decides, and an agent addresses a term by its address. A frame of x² + 1 → x³ + 1 at 854 × 480 on one CPU thread takes 1/13 of Manim's time with its Cairo renderer (0.066 ms against 0.947 ms), and over ten such animations — scripts, a fraction, e^{iπ}, a sum to its closed form, a radical, a square expanded, an integral, an identity, a derivative — 1/14.7 (0.086 ms against 1.195), every one of the ten ahead, 11.9× to 16.9× ([the comparison](https://github.com/meng-engine/showcase/blob/main/tests/bench/competitors/README.md)). <!-- claim:hanim.formula-playback -->

## Agent surface

Part of the engine's subject (`animation`, [hanim](../../.)): a picture is an object whose parts an agent addresses by name (a formula's by its tree address, `formula.0.sup`), places, plays, seeks and reviews through the engine's catalog. Refusals name the way out (`describe(MathError)`, `describe(FormulaError)`): an empty range, too many ticks or arrows, a non-finite option, LaTeX outside the subset.

## Experimental (release 0.1)

- **Target**: the mathematical pictures of an explanatory video (Manim's `Axes`, `NumberPlane`, graphs, fields) as objects of hanim's one engine, seekable to the bit, with formulas that morph by structure.
- **Now**: six objects and formulas headless, drawn by the CPU reference through hanim's bridge ([math_test](tests/math_test.cpp), [formula_test](tests/formula_test.cpp)); the graph within its tolerance, broken at poles; formulas written in and morphed by structure.
- **Gap**: no labels on the axes yet; no 3D; no document kind in the studio (F7); a term that moves to another address (beyond a group of one becoming a group) fades instead of moving.
- **Limits**: a curve's tolerance is checked at its probes (a quarter, 0.38, the middle, three quarters of each chord), not proved; an arrow is a part (a field of 4096 at most).
- **Graduation to preview**: formulas and labels, the studio's `graph` documents, a second consumer.

`mcpp test -p sunrisepeak.hanim.math`
