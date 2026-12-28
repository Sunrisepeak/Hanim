# The bridge to mrender

`sunrisepeak.hanim.visual` ([modules/visual](../modules/visual)) holds every tie of hanim to the renderer: the visual
representation, the recording of a program's frames into mrender's display list, SVG, Lottie and drawn-path effects.
The core knows no renderer. It knows display lists, not views.

## Matter and morph (`hanim.visual`)

- **Matter** (`Matter::extract`): a range of a display list taken apart into pieces, each a drawable command or a
  group drawn whole, with what it is drawn under (transform, clips, plain layers' opacity) and whose it is (node keys
  from the caller). A style's effect layer around everything is kept as the wrapper.
- **Morph**: two matters are matched by node and place, then by meaning, then glyph by glyph inside matched text runs
  (their longest common subsequence), and drawn between them as a pure function of time. Matched pieces travel
  (transform, rectangles, radii, OKLab colours, paths of the same verbs, glyphs); what only one has fades. Before the
  start it is the first drawing; settled, the second's pixels exactly. Curves are tweens or springs; an interrupted
  morph carries its velocity. Pieces start together, in document order or by distance from the middle.
- **Options.** `vertex_path` sends matched paths along a `PointPath`. `turn` moves a matched pair along the similarity
  that best carries one onto the other raised to the power t: points go on arcs about its fixed point, the rest along
  lines ([turn_test](../modules/visual/tests/visual/turn_test.cpp)). The default is linear. Invalid controls or
  unrepresentable geometry are reported through `path_morphs()`.

## Recording frames (`hanim.render.vector`)

`PreparedVector::bind(geometry, effects, materials)` retains immutable geometry and effect plans; a material binds two
paints (`PreparedPaintMix`) to a named part. Binding checks the CPU effects the renderer has: names, defaults, ranges
and schemas. Unknown or backdrop effects, images, image masks, lit materials and mixed inputs are refused. Effect
registry generations are checked at each record.

`record(frame, values, destination, scratch)` checks the frame's provenance and sizes, finite geometry and parameter
ranges, records into scratch and appends only on success, so a failure leaves the destination untouched.
`PreparedImageEffects::bind` exposes the parameter-only binding for consumers that own their geometry. A frame whose
outline its host made (a combination) is drawn like any other.

`PreparedVectorProgram::bind(prepared_program)` binds every segment and image scope; drawing follows author preorder, so
a scope is contiguous, and ordered effects run first to last after child output. It uses sampled solid fills;
gradient materials are the single-object API's. A rebind is needed after a retarget changes the prepared geometry.
The adapter does not allocate on the warm path; the CPU effects' own layers do.

## SVG (`hanim.svg`, feature `svg`)

`svg::to_object(document)` maps mlibs.svg's tree to one object: a part a container, a shape or a glyph of text the
caller sets, each with its element's id. Linear gradients become materials. What a part cannot hold is refused at the
element's line and column with what to write instead: unset text, images, clip paths, masks, filters, markers,
patterns, a radial gradient with a focal radius, linear-RGB mixing, opacity over overlapping things.

[svg_test](../modules/visual/tests/visual/svg_test.cpp) holds it to resvg's static suite: of 608 files 564 are taken
whole, each within one pixel in a thousand differing by more than 64 of 255 (dashes along curves within two), over 200
identical; 44 are refused by their reasons and five differ by design.

## Lottie (`hanim.lottie`, feature `lottie`)

`lottie::import` maps mlibs.lottie's model to hanim's values: keys on eases, spatial tangents as curves, trim,
repeater, parents, precompositions, masks, mattes, blend modes, gradients, slots and set text. Each property is a pure
function of the frame. Refused, at its JSON pointer: expressions, effects, 3D layers, images, merge, offset, pucker,
zig-zag and twist modifiers, a mask's expansion.

Against ThorVG 1.0.4 and Skottie over mlibs.lottie's corpus (2026-12-23): of the 43 files nothing is refused of, 202 of 215 frames
are alike with ThorVG and 210 with either, a frame counted alike when at most 1 % of its pixels are more than 64 of 255
apart; of the other five, a matte drawn through its own matte, the three differ
([lottie_test](../modules/visual/tests/visual/lottie_test.cpp)).

`lottie::bake(sample, options)` writes a drawing over time as a Lottie animation, sampled at every frame and keyed only
where things change; `hanim document.export` uses it.

## Ink (`hanim.visual:ink`)

The core's trim, repeater and range selector recorded into the display list: `stroke_trimmed`, `repeated`, `masked`
(a track matte, by alpha or luminance) and `style_glyph_range`. Each is a function of its numbers, held over its whole
course by [ink_test](../modules/visual/tests/visual/ink_test.cpp).

`mcpp test -p sunrisepeak.hanim.visual`.
