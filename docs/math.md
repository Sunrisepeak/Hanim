# Mathematical pictures

`hanim.math` ([modules/math](../modules/math)) makes axes, number lines and planes, graphs, curves, vector fields and
formulas as hanim objects of named parts, so the engine animates them and an agent addresses a part by its name.

Curves are sampled by `mlibs.geom`'s `sample_curve` in stage pixels: each chord within the tolerance (a quarter pixel
by default) of the curve at its probes, broken where the curve leaves the plane, is not finite or jumps (`tan x` is
pieces). The same function gives the same points.

## Formulas

`typeset(latex, font, options)` reads a formula (mlibs.text's LaTeX subset), lays it out in a math face over its MATH
table and makes it an object: a part a node of the formula's tree, named by its address (`formula`, `formula.0.sup`,
`formula.0.den.body`), its glyphs' outlines and rules as contours.

- **`write_terms(object, formula)`** writes term by term in reading order: each outline drawn along its strokes, then
  its fill coming up as the outline recedes.
- **`match(from, to)`** gives both formulas as objects with the same parts in the same order (the union of their nodes
  by address), so `anim::morph` turns one into the other by structure: a term at both ends morphs and moves; a term at
  one end fades where it stands; a group that grows (`b` to `b+c`) is its first member, so `b` moves and does not
  fade. From `x^2` to `x^3` only `formula.0.sup` changes; a fraction's bar stretches as its denominator grows.
- **`aligned(anchor, formula)`** moves a formula so that one of its nodes (its first relation by default) stands where
  the anchor's does.
- **`derive(steps, font, options)`** sets each step aligned to the one before and turns it into the next by `match`;
  `moved` lists what moves or changes per transition, and what is the same at both ends stands still.
  `play(derivation, registry, options)` holds each step and morphs it into the next.

The tree, not author-grouped strings, decides the matching. Speed against Manim is stated in the
[package README](../modules/math/README.md).

![Written in term by term](../modules/math/media/formula-write.png)
![x² to x³: only the exponent moves](../modules/math/media/formula-square-to-cube.png)
![a/b to a/(b+c): the bar stretches, + and c fade in](../modules/math/media/formula-bar-stretch.png)

Each animation is sampled over its whole course in [formula_test](../modules/math/tests/formula_test.cpp): 601 moments
of the writing and 120 steps of each morph, other parts unchanged to the bit.

`mcpp test -p sunrisepeak.hanim.math`.
