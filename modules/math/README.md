# hanim.math

Mathematical pictures as hanim objects: axes, a number line, a number plane, a function's graph, a parametric curve, a vector field, a formula — each an `ObjectDescription` of named parts, so the engine animates it as any other object (drawn in along its strokes, morphed, coloured) and an agent addresses a part by its name. Formulas come from mlibs.text's formula layouts (design 2026-12-20 §25.2, F5): hanim reads the layout, it does not lay out. Experimental (D-199).

![A number plane with two graphs on it, y = 3 sin x · e^(−0.08x²) and tan x broken at its poles](media/graphs-on-a-plane.png)

```cpp
import hanim.math;
namespace math = hanim::math;

const math::Plane plane{.x = {-7, 7, 1}, .y = {-4, 4, 1}, .size = {640, 360}};
auto grid = *math::number_plane(plane);
auto wave = *math::function_graph(plane, [](double x) { return std::sin(x); });   // within ¼ px of the curve
auto swirl = *math::vector_field(plane, [](hanim::Vec2 at) { return hanim::Vec2{-at.y, at.x}; });
```

| Object | Parts |
|---|---|
| `axes(plane)` | `axes`, `axis.x`, `axis.y`, `tip.x`, `tip.y`, `ticks.x`, `ticks.y`: through the origin (or the nearer edge), a tick at each step |
| `number_line(range, start, length)` | `number-line`, `line`, `tip`, `ticks`, `minor-ticks` |
| `number_plane(plane)` | `number-plane`, `grid.minor`, `grid.x`, `grid.y` and the axes' parts over them |
| `function_graph(plane, f)` | `function-graph`, `graph` (a contour a piece) |
| `parametric_curve(plane, curve, from, to)` | `parametric-curve`, `curve` |
| `vector_field(plane, field)` | `vector-field`, `arrow.<i>.<j>` (i from the left, j from the bottom): the longest `longest` of the spacing, coloured by length |

Curves are sampled by mlibs.geom's `sample_curve` in the stage's pixels: each chord within the tolerance (¼ pixel by default) of the curve at its probes, points where it bends, broken where it leaves the plane, is not finite or jumps (tan x is pieces). The same function, the same points.

| | |
|---|---|
| ![axes](media/axes.png) | ![a number line](media/number-line.png) |
| ![a Lissajous figure](media/parametric-curve.png) | ![a vector field](media/vector-field.png) |

## Formulas

`typeset(latex, font, options)` reads a formula with mlibs.text (its LaTeX subset), lays it out in a math face (appendix G over the face's MATH table) and makes it an object: a part a node of the formula's tree, named by its address (`formula`, `formula.0.sup`, `formula.0.den.body`), placed where its box is from its parent's, its glyphs' outlines and its rules its contours.

- **`write_terms(object, formula)`** — term by term in reading order: each term's outline drawn along its strokes (`trim_end`), then its fill coming up as the outline recedes; before its turn a term shows nothing, at the end no outline is left.
- **`match(from, to)`** — the two formulas as objects with the same parts in the same order (the union of their nodes by address), so `anim::morph` turns one into the other by structure: a term at both ends morphs its glyphs and moves; a term at one end only fades where it stands, moving as its parent moves; a group of one that becomes a group of more (`b` → `b+c`) is that group's first, so `b` moves and does not fade. `x^2` → `x^3`: only `formula.0.sup` changes, every other part is the same at every step; a fraction's bar (`formula.0`) stretches continuously as its denominator grows.
- **`aligned(anchor, formula)`** — the formula moved so that a node of it (its first relation by default) stands where the anchor's does: equations aligned at their `=`.

Manim's `TransformMatchingTex` matches by strings the author groups; here the tree decides, and an agent addresses a term by its address. A frame of x² + 1 → x³ + 1 at 854 × 480 on one CPU thread takes 1/13 of Manim's time with its Cairo renderer (0.114 ms against 0.948 ms; [the comparison](https://github.com/meng-engine/showcase/blob/main/bench/competitors/README.md)). <!-- claim:hanim.formula-playback -->

![Written in term by term: eight moments of a/(b) over √(x²+1)](media/formula-write.png)
![x² → x³: only the exponent moves](media/formula-square-to-cube.png)
![a/b → a/(b+c): the bar stretches, + and c fade in where they stand](media/formula-bar-stretch.png)

Each animation is sampled over its whole course in [formula_test](tests/formula_test.cpp): 601 moments of the writing (drawn and filled only ever more, nothing before its turn, the terms in order), 120 steps of each morph (the other parts unchanged to the bit, the exponent's points and the bar's width moving by small steps, the bar only growing).

## Agent surface

Part of the engine's subject (`animation`, [hanim](../../.)): a picture is an object, its parts addressed by the names above; an agent places, plays, seeks and reviews it through the engine's catalog. Refusals (`describe(MathError)`): an empty range, more ticks or arrows than a picture holds, a plane or option not finite, a curve beyond its point budget — each with its way out. A formula's parts are its nodes by address (`formula.0.sup`); its refusals (`describe(FormulaError)`): no font, LaTeX outside the subset (the byte, what and the way out), a node the face cannot set, an outline it cannot take, writing in without an outline, an address not in both. Not here: numbers on the axes as formulas (a label part); 3D surfaces and axes (§25.5 T5).

## Experimental (release 0.1, D-199)

- **Target**: the mathematical pictures of an explanatory video (Manim's `Axes`, `NumberPlane`, graphs, fields) as objects of hanim's one engine, seekable to the bit, with formulas that morph by structure.
- **Now**: six objects and formulas headless, drawn by the CPU reference through hanim's bridge ([math_test](tests/math_test.cpp), [formula_test](tests/formula_test.cpp)); the graph within its tolerance, broken at poles; formulas written in and morphed by structure.
- **Gap**: no labels on the axes yet; no 3D; no document kind in the studio (F7); a term that moves to another address (beyond a group of one becoming a group) fades instead of moving.
- **Limits**: a curve's tolerance is checked at its probes (a quarter, 0.38, the middle, three quarters of each chord), not proved; an arrow is a part (a field of 4096 at most).
- **Graduation to preview**: formulas and labels, the studio's `graph` documents, a second consumer.

```sh
mcpp test -p sunrisepeak.hanim.math
```
