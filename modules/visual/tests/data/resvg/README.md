# resvg's static cases that hanim.svg takes whole

512 SVG files of resvg's test suite at
https://github.com/linebender/resvg/tree/d08bae066591076d8a77abf5b834ad19b91ea9c2/crates/resvg/tests/tests
(the 35 directories mlibs.svg compares with usvg: `shapes/*`; `structure/` defs, g, style, style-attribute, svg,
symbol, transform, use; `painting/` color, display, fill, fill-opacity, fill-rule, opacity, stroke and its `stroke-*`
directories, visibility; `paint-servers/` linearGradient, radialGradient, stop, stop-color, stop-opacity), unchanged,
with resvg's own picture of each (`<group>/<directory>/<name>.png`, unchanged). Of the 608 files there, these are the
ones the mapping takes with nothing refused; the other 96 each carry a refusal (a text, a dashed stroke, a clip path,
a nested viewport's clip that cuts, a radial gradient with a focal radius …) and five differ from resvg by design
(the test lists them). One file per directory, `<group>.<directory>.txt`; a record begins with a line `%%% <name>.svg`.
The suite is the Resvg Authors', under MIT or Apache-2.0 (LICENSE-MIT is upstream's).

`tests/visual/svg_test.cpp` maps each with hanim.svg, draws it through hanim.render.vector on mrender's CPU renderer at
the picture's size, and compares the two pixel by pixel.
