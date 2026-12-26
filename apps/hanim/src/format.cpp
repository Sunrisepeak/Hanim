module hanim.studio;

import std;
import :format;

namespace hanim::studio {

namespace {

constexpr std::array parts{
    FormatPart{"document", "the whole of it: the stage, its objects, one program",
        "`version` 1; `size` [width, height] in pixels, x to the right, y down; `background`; `objects`, drawn in their order; `program`, one step. Beside them, each optional: `emitters`, `look`, `world`. "
        "Every moment is a function of the document and the time. Names are lowercase letters, digits, - and _; colours \"#rrggbb\" or \"#rrggbbaa\"; angles degrees; times seconds.",
        R"json("objects": [{"id": "ball", "shape": {"circle": 24}, "fill": "#ff8a3d", "at": [120, 160]}], "program": {"do": "move_to", "object": "ball", "to": [360, 160], "duration": 1})json"},
    FormatPart{"film", "what holds a film together: found by looking at films side by side, not known",
        "One light goes through it — a lamp, `glow` and `reach` — and things answer: letters, points, the air (`look`). A stage in space has a ground, a faint second `cloud` on a low `surface`: what stands on it stands. "
        "The subject is large: a figure two thirds of the stage high, a word over half of it wide, nothing cut by an edge. A colour says one thing: the term θ in the colour of what is θ (`\\textcolor`), its lines in the picture too. "
        "A strike is three things: what comes before it, the contact (squashed, a flash, sparks), and what it moves a few frames later. What changes has a shape at every moment: draw the moments between (`document render --at`), five to a change, not its ends. "
        "The next scene begins in what is left of the last: no empty stage between. A beat still before the next; the last picture held a second.",
        ""},
    FormatPart{"shapes", "what an object is: rect, circle, ellipse, polygon, star, path, text, formula, graph, picture",
        "One key says the shape, about the object's own origin, which stands `at` [x, y]. `rect` [w, h], or {\"size\", \"radius\"}; `circle` r; `ellipse` [rx, ry]; `polygon` its points; `star` {\"points\", \"outer\", \"inner\"}; "
        "`path` SVG path data; `formula` {\"latex\", \"size\"}, its origin the start of its baseline, a term in a colour of its own by `\\textcolor{#ff8a3d}{\\theta}`; `graph` functions of x on axes, its origin the top left. An object may have `rotation` (degrees), `scale`, `stroke`; "
        "`hidden`: drawn only from the beginning of its first step to the end of its last (a morph's target, which no step moves: never); `pinned`: `view_to` does not move it. An outline made of others' is `combine`, a part of its own; `line` and `trace` are in `links`, a file or another animation in `picture`; one drawn within another's outline, `inside`.",
        R"json("objects": [{"id": "card", "shape": {"rect": {"size": [160, 90], "radius": 12}}, "fill": "#223", "stroke": {"color": "#8af", "width": 2}, "at": [120, 80], "rotation": 5},
  {"id": "oval", "shape": {"ellipse": [40, 20]}, "fill": "#4c8"}, {"id": "arrow", "shape": {"polygon": [[0, -10], [20, 0], [0, 10]]}, "fill": "#fff"},
  {"id": "star", "shape": {"star": {"points": 5, "outer": 30, "inner": 13}}, "fill": "#fc4"}, {"id": "tick", "shape": {"path": "M0 0L10 12L30 -14"}, "stroke": {"color": "#4c8", "width": 5}},
  {"id": "euler", "shape": {"formula": {"latex": "\\textcolor{#ff8a3d}{e^{i\\pi}}+1=0", "size": 48}}, "fill": "#fff"},
  {"id": "plot", "shape": {"graph": {"x": [-4, 4, 1], "y": [-1, 1, 1], "size": [300, 120], "functions": [{"y": "sin(x)", "color": "#fc4"}]}}, "stroke": {"color": "#888", "width": 1}}],
  "program": {"do": "wait", "duration": 1})json"},
    FormatPart{"combine", "one outline from others', live: a window cut, a lens, a union",
        "{\"combine\": {\"how\": unite | subtract | intersect | exclude, \"of\": two ids or more, \"keep\": false}}: at every moment the outlines of `of` as they stand then (moved, turned, scaled, morphed), so it follows them; `subtract` takes each later one from the first; one may be a `combine`, or a split text. "
        "What is in `of` is not drawn (`keep`: drawn too); their paint does not count, and one scaled to nothing takes nothing. The result has its own `fill`, `stroke` and steps. Its origin is where the first of `of` stands: at rest it lies on its parts; `at` sets it down elsewhere. "
        "A morph from it starts at its outline of that moment, one into it arrives at its outline as it ends.",
        R"json("objects": [{"id": "card", "shape": {"rect": {"size": [220, 130], "radius": 18}}, "fill": "#000", "at": [240, 160]}, {"id": "lens", "shape": {"circle": 48}, "fill": "#000", "at": [60, 160]},
    {"id": "window", "shape": {"combine": {"how": "subtract", "of": ["card", "lens"]}}, "fill": "#5ac8fa", "stroke": {"color": "#fff", "width": 2}}], "program": {"do": "move_to", "object": "lens", "to": [420, 160], "duration": 2})json"},
    FormatPart{"inside", "within another's outline: wipe, spotlight",
        "`inside`: an object's id (a split text: its letters together). It is drawn only where that object's outline is at that moment — as it stands then, moved, turned, scaled, morphed or combined —, its edges as smooth as any outline's. "
        "The other is drawn or not as its own `hidden` and paint say: to only cut with it, give it no `fill` and no `stroke`. What is inside one that is inside another is inside both; a ring is refused, and a `graph`, `line` or `trace` has no inside. A combination takes such an object's outline whole. "
        "Lottie export refuses it; a page's player does not play it.",
        R"json("objects": [{"id": "title", "shape": {"text": {"text": "hanim", "size": 120, "weight": 900}}, "fill": "#223", "at": [240, 110]},
    {"id": "sky", "shape": {"rect": [400, 90]}, "fill": {"linear": [[-200, 0], [200, 0]], "stops": ["#ff8a3d", "#8a5cff"]}, "at": [-160, 110], "inside": "title"},
    {"id": "spot", "shape": {"circle": 46}, "at": [80, 230]}, {"id": "words", "shape": {"text": {"text": "seen in the light", "size": 40}}, "fill": "#fff", "at": [240, 230], "inside": "spot"}],
  "program": {"do": "parallel", "items": [{"do": "move_to", "object": "sky", "to": [240, 110], "duration": 1.5}, {"do": "move_to", "object": "spot", "to": [400, 230], "duration": 1.5}]})json"},
    FormatPart{"links", "said by relation: a place taken from another, a line between two, the way one has gone",
        "Found at every moment from the others. `at` may be taken: {\"node\": id, \"size\": 0 … 1, \"plus\": [x, y]}, where a node of the world is seen through the camera (`size`: how much as near as it is it shows; 1 as a thing in space), "
        "or one coordinate or both: [520, {\"y\": \"dot\", \"plus\": 0}], an object's or a node's. Its own steps move what is not taken (`move_by` [dx, 0]); it may glow, carry emitters and morph. "
        "Shape {\"line\": [a, b]}: a stroke between two ends, each an object, a node or [x, y]. Shape {\"trace\": {\"of\": id, \"from\": s or a marker, \"until\": …}}: the way that object has gone, growing, smooth. "
        "`of` a node's id: the way that node has gone in the world, seen by the camera as it is at each moment, as wide as each place is near (morph into a closed shape; no `write_in`). "
        "A line and a trace have no `at`, turn or scale and are not moved: fade them, `write_in`, `morph` into an open `path`. A `stroke` may be a gradient; `glow` alone makes them give off light.",
        R"json("objects": [{"id": "dot", "shape": {"circle": 8}, "fill": "#ff8a3d", "at": [120, 250]},
    {"id": "pen", "shape": {"circle": 5}, "fill": "#fff", "at": [240, {"y": "dot"}]}, {"id": "reach", "shape": {"line": ["dot", "pen"]}, "stroke": {"color": "#8af8", "width": 1}},
    {"id": "wave", "shape": {"trace": {"of": "pen"}}, "stroke": {"color": {"linear": [[240, 0], [440, 0]], "stops": ["#ffd23d", "#ff6b6b"]}, "width": 3}}],
  "program": {"do": "parallel", "items": [{"do": "orbit", "object": "dot", "radius": 70, "period": 2}, {"do": "move_by", "object": "pen", "by": [200, 0], "duration": 2, "ease": "linear"}]})json"},
    FormatPart{"picture", "a picture or another animation inside",
        "{\"picture\": {\"file\": \"boards/a.webp\" | \"animation\": {…a document}, \"size\": [w, h], \"radius\", \"start\", \"speed\", \"loop\"}}: a box about the origin filled with it, centred, what sticks out cut; placed, turned, scaled and faded like any object, not filled or morphed. "
        "At the object's moment t it shows its own `start` + `speed` × t (0 holds one), held at its end unless `loop`. A file: PNG, JPEG, WebP, or a moving WebP or PNG, beside the document. An animation: drawn with its world and look at the size it is seen; `animation({…})` of another module.",
        R"json("size": [400, 200], "objects": [{"id": "screen", "shape": {"picture": {"size": [180, 100], "radius": 10, "loop": true, "animation":
    {"version": 1, "size": [180, 100], "objects": [{"id": "dot", "shape": {"circle": 12}, "fill": "#ff8a3d", "at": [30, 50]}], "program": {"do": "move_to", "object": "dot", "to": [150, 50], "duration": 1}}}}, "at": [200, 100]}],
  "program": {"do": "wait", "duration": 2})json"},
    FormatPart{"text", "words, whole or a letter at a time",
        "`text` words, or {\"text\", \"size\": pixels an em, \"weight\": 100 … 900, \"spacing\", \"align\": centre | left | right, \"face\": sans | mono}. Its origin is the middle of the line (its left or right end by `align`). Whole, it is one outline: it morphs into and out of any shape. `mono`: every letter as wide as the others. "
        "`split`: \"letters\" or \"words\": a step on it is taken by each in turn, `each` seconds apart. A gradient lies over all of it.",
        R"json("objects": [{"id": "title", "shape": {"text": {"text": "hello", "size": 90, "weight": 800, "split": "letters"}}, "fill": {"linear": [[-120, 0], [120, 0]], "stops": ["#ffb35c", "#8a5cff"]}, "at": [240, 160]},
    {"id": "code", "shape": {"text": {"text": "mcpp build", "size": 32, "face": "mono"}}, "fill": "#8af", "at": [240, 250]}],
  "program": {"do": "sequence", "items": [{"do": "pop_in", "object": "title", "each": 0.05}, {"do": "sink_out", "object": "title", "each": 0.03}]})json"},
    FormatPart{"fill", "one colour, or a gradient along a line or out from a centre",
        "`fill` \"#rrggbb\" (a `stroke`'s `color` alike), or {\"linear\": [[x, y], [x, y]], \"stops\": […]}, or {\"radial\": [x, y, r], \"stops\": […]}, in the object's own coordinates. `stops`: colours evenly apart, or each with its place [0 … 1, colour].",
        R"json("objects": [{"id": "sun", "shape": {"circle": 40}, "fill": {"radial": [-10, -12, 60], "stops": [[0, "#fff3d0"], [0.6, "#ff8a3d"], [1, "#c43"]]}, "at": [100, 100]}], "program": {"do": "wait", "duration": 1})json"},
    FormatPart{"composing", "sequence, parallel, stagger, loop, wait, marker",
        "`sequence` and `parallel` have `items`; `stagger` starts each `step` seconds after the one before; `loop` repeats its one `item`, `count` times, `alternate` to and fro; `wait` a `duration`; `marker` names a moment, for `document.at`, an emitter's `start`, a `rewind`. They nest.",
        R"json("objects": [{"id": "a", "shape": {"circle": 9}, "fill": "#fff"}, {"id": "b", "shape": {"circle": 9}, "fill": "#8af"}],
  "program": {"do": "sequence", "items": [{"do": "stagger", "step": 0.1, "items": [{"do": "fade_in", "object": "a"}, {"do": "fade_in", "object": "b"}]}, {"do": "marker", "name": "both"},
    {"do": "loop", "count": 3, "alternate": true, "item": {"do": "parallel", "items": [{"do": "move_by", "object": "a", "by": [30, 0]}, {"do": "wait", "duration": 0.2}]}}]})json"},
    FormatPart{"moves", "from where it is to somewhere: move, rotate, scale, fill, fade, morph, drop, arc_to, swap, reorder, turn",
        "Each names its `object`, and a `duration` with an `ease`, or a `spring` {\"stiffness\", \"damping\", \"mass\"} that takes as long as it settles. `move_to` `to`, `move_by` `by`; `rotate_to` and `rotate_by` `degrees`; `scale_to` `to`, `scale_by` `by`: a factor or [x, y]; `fill_to` `color`; `fade_to` `opacity`, the whole object's, until another fade or an entrance; "
        "`morph` `into` another object (a formula into a formula, term by term); `drop` `by`, with `bounces`, `restitution`, `squash`, `stretch`; `arc_to` `to` with `bend` (−2 … 2: how far to the side); `swap` `with` another `by` [x, y]; `reorder` `objects` `by` an offset each; `turn` `degrees` about its middle. "
        "Place, turn, size, fill and opacity are apart: steps on different ones may overlap, two on the same one may not; a morph is all of them at once.",
        R"json("objects": [{"id": "a", "shape": {"rect": [40, 40]}, "fill": "#fff", "at": [60, 60]}, {"id": "b", "shape": {"circle": 24}, "fill": "#8af", "at": [200, 60]}, {"id": "c", "shape": {"star": {"points": 5, "outer": 26, "inner": 12}}, "fill": "#fc4", "hidden": true, "at": [60, 60]}],
  "program": {"do": "sequence", "items": [{"do": "move_to", "object": "a", "to": [90, 60], "spring": {"stiffness": 170, "damping": 14}}, {"do": "move_by", "object": "a", "by": [-30, 0], "ease": "out_cubic"},
    {"do": "rotate_to", "object": "a", "degrees": 45}, {"do": "rotate_by", "object": "a", "degrees": -45}, {"do": "scale_to", "object": "a", "to": 1.2}, {"do": "scale_by", "object": "a", "by": [0.9, 0.9]},
    {"do": "fill_to", "object": "a", "color": "#f55"}, {"do": "fade_to", "object": "b", "opacity": 0.4}, {"do": "morph", "object": "a", "into": "c", "duration": 0.8}, {"do": "drop", "object": "b", "by": [0, 120], "bounces": 2},
    {"do": "arc_to", "object": "b", "to": [80, 180], "bend": 0.4}, {"do": "swap", "object": "a", "with": "b", "by": [140, 120]}, {"do": "reorder", "objects": ["a", "b"], "by": [[10, 0], [-10, 0]]}, {"do": "turn", "object": "a", "degrees": 90}]})json"},
    FormatPart{"entrances", "how a thing comes and goes, by name",
        "In: fade_in, rise_in, sink_in (`distance`), slide_in (`from` [x, y]), settle_in (`scale`), pop_in, zoom_in, spin_in (`degrees`), unfold_in, write_in, drop_in (`height`). Out: fade_out, rise_out, sink_out, slide_out (`to`), settle_out, pop_out, zoom_out, spin_out, fold_out, unwrite. "
        "Each has its own duration and ease unless it is given one. An object whose first step comes in is not there before it; one that has gone out stays unseen until it comes in again.",
        R"json("objects": [{"id": "a", "shape": {"circle": 24}, "fill": "#fff", "at": [80, 80]}], "program": {"do": "sequence", "items": [{"do": "fade_in", "object": "a"}, {"do": "fade_out", "object": "a"}, {"do": "rise_in", "object": "a", "distance": 30}, {"do": "rise_out", "object": "a"},
    {"do": "sink_in", "object": "a"}, {"do": "sink_out", "object": "a"}, {"do": "slide_in", "object": "a", "from": [-60, 0]}, {"do": "slide_out", "object": "a", "to": [60, 0]}, {"do": "settle_in", "object": "a"}, {"do": "settle_out", "object": "a"}, {"do": "pop_in", "object": "a"}, {"do": "pop_out", "object": "a"},
    {"do": "zoom_in", "object": "a"}, {"do": "zoom_out", "object": "a"}, {"do": "spin_in", "object": "a"}, {"do": "spin_out", "object": "a"}, {"do": "unfold_in", "object": "a"}, {"do": "fold_out", "object": "a"}, {"do": "write_in", "object": "a"}, {"do": "unwrite", "object": "a"}, {"do": "drop_in", "object": "a"}]})json"},
    FormatPart{"cues", "to draw the eye, and to keep alive: pulse, shake, bounce …; bob, breathe, orbit …",
        "Once: pulse (`scale`), shake (`amplitude` [x, y]), wobble (`degrees`), bounce (`height`), flash (`times`), heartbeat (`scale`), rubber_band, swing (`degrees`), tada, nudge (`by`). Again and again, each with a `period` and a `count`: bob (`amplitude`), breathe (`scale`), spin, sway (`degrees`), orbit (`radius`: round a point that far above where it is), blink.",
        R"json("objects": [{"id": "a", "shape": {"circle": 24}, "fill": "#fff", "at": [80, 80]}], "program": {"do": "sequence", "items": [{"do": "pulse", "object": "a", "scale": 1.2}, {"do": "shake", "object": "a"}, {"do": "wobble", "object": "a"}, {"do": "bounce", "object": "a"}, {"do": "flash", "object": "a"}, {"do": "heartbeat", "object": "a"},
    {"do": "rubber_band", "object": "a"}, {"do": "swing", "object": "a"}, {"do": "tada", "object": "a"}, {"do": "nudge", "object": "a"}, {"do": "bob", "object": "a", "period": 1, "count": 2}, {"do": "breathe", "object": "a"}, {"do": "spin", "object": "a"}, {"do": "sway", "object": "a"}, {"do": "orbit", "object": "a", "radius": 30, "period": 1.6}, {"do": "blink", "object": "a"}]})json"},
    FormatPart{"ease", "how a step goes from its start to its end",
        "`linear`; `in_`, `out_`, `in_out_` with quad, cubic, quart, quint, sine, expo, circ, back, elastic, bounce; `smoothstep`; `cubic-bezier(x1, y1, x2, y2)`; `steps(n)`; `spring(stiffness, damping, mass)` over the step's duration. What falls: in_quad. What arrives: out_cubic.",
        R"json("objects": [{"id": "a", "shape": {"circle": 9}, "fill": "#fff"}], "program": {"do": "sequence", "items": [{"do": "move_to", "object": "a", "to": [90, 0], "ease": "out_back"}, {"do": "move_to", "object": "a", "to": [0, 0], "ease": "cubic-bezier(0.2, 0, 0, 1)"}, {"do": "move_to", "object": "a", "to": [90, 0], "ease": "spring(170, 14, 1)"}]})json"},
    FormatPart{"emitters", "particles: sparks, a trail, dust",
        "Each is somewhere: `at` [x, y], or `on` an object as it moves. A burst of `count` at `start` (seconds, or a marker's name), or a `rate` a second `for` so long; none seen after `until`. `speed` and `life`: a number, or [mean, ±]; `direction` (−90 is up) and `cone` (180: every way); `gravity` [x, y], `drag`, `scatter`; `size` and `color`: [born, at the end]; "
        "`light` false: laid over, not added; `under` an object. A grain's place is found from the time alone: a sought moment is the one played.",
        R"json("objects": [{"id": "dot", "shape": {"circle": 9}, "fill": "#ff8a3d", "at": [60, 100]}], "emitters": [{"on": "dot", "rate": 200, "for": 1, "life": [0.6, 0.2], "speed": [40, 30], "size": [6, 0], "color": ["#ffd28a", "#ff4d6d00"]},
    {"at": [300, 100], "start": "there", "count": 60, "speed": [300, 200], "gravity": [0, 900], "drag": 1}], "program": {"do": "sequence", "items": [{"do": "move_to", "object": "dot", "to": [300, 100], "duration": 1}, {"do": "marker", "name": "there"}, {"do": "wait", "duration": 1}]})json"},
    FormatPart{"look", "what the picture is seen through, and what lights it: `night` in one word; bloom, a shutter, the air, lamps",
        "`\"look\": \"night\"` is a whole one: light on black blooms, the air shows it, a film's shutter, darker corners (`clean`: the shutter alone; {\"like\": \"night\", …} changes one). "
        "A lamp: an object (or a world's node) with `glow`, how strong, and `reach`, how far (pixels; the world's units): its colour lights the letters, points and meshes near it, and the air. Without `reach` it lights nothing. "
        "By hand: `bloom` {\"threshold\": light above it spreads, \"radius\": pixels, \"strength\"}; `shutter` {\"angle\": of a frame's 360, 180 is film's, \"samples\"}: motion blur by looking at the frame many times, as many as what moves needs unless `samples` says; `rate` the frames a second the shutter is of; `exposure`; `vignette` 0 … 1; `grade` {\"contrast\", \"saturation\", \"shadows\": a colour the dark leans to, \"lights\": one the light does}; `grain` 0.03 is a film's; `air` {\"haze\": how much of the lamps' light it shows, \"fade\": how far beyond what the camera looks at things are down to a third}. `background` [\"#middle\", \"#edges\"] is softer than one colour.",
        R"json("objects": [{"id": "a", "shape": {"circle": 20}, "fill": "#ff8a3d", "at": [80, 80], "glow": 1.2, "reach": 260}, {"id": "word", "shape": {"text": {"text": "hello", "size": 60}}, "fill": "#ffffff", "at": [160, 180]}], "background": ["#0a0e1a", "#000000"], "look": {"like": "night", "bloom": {"threshold": 0.6, "radius": 16, "strength": 0.7}, "shutter": {"angle": 180, "samples": 8}, "air": {"haze": 0.1}, "vignette": 0.3, "rate": 60}, "program": {"do": "move_to", "object": "a", "to": [400, 80]})json"},
    FormatPart{"stage", "the view of the plane, and time turned back: view_to, rewind",
        "`view_to` looks `at` [x, y] with a `zoom` and `degrees`, all but what is `pinned`. `rewind` takes time back `to` a marker or a moment: everything goes the way it came, grains and camera with it, but what a later step moves, for which time goes on.",
        R"json("objects": [{"id": "a", "shape": {"circle": 20}, "fill": "#fff", "at": [80, 80]}, {"id": "word", "shape": {"rect": [80, 8]}, "fill": "#8af", "at": [240, 290], "pinned": true}], "program": {"do": "sequence", "items": [{"do": "drop", "object": "a", "by": [0, 160]}, {"do": "view_to", "at": [80, 240], "zoom": 2},
    {"do": "parallel", "items": [{"do": "rewind", "to": 0, "duration": 1.5}, {"do": "fade_in", "object": "word"}]}]})json"},
    FormatPart{"world", "a stage in space behind the plane: meshes, light, a camera",
        "`camera` (part `camera`), `light` the way the sun's light goes, or {\"toward\", \"color\", \"strength\"}, `ambient` the colour of the light from everywhere, `shadows` true: what stands between a light and a surface keeps the light from it; `reflections` true: a surface of `roughness` up to 0.5 shows the meshes about it (a picture and a film; a window's device does not yet); `nodes`, y up. A node's `mesh`: `box` [w, h, d], `sphere` r, `cylinder` {\"radius\", \"height\"}, `text` {\"text\", \"size\": an em, \"weight\", \"thickness\"}: words standing on their baseline, `plate` {\"path\": SVG path data, \"thickness\", \"unit\"}, `surface` {\"y\": \"0.3*sin(2x)*cos(2z)\"} (its height over x and z; \"x\", \"z\": [from, to]), `axes` length, `gltf` a file beside the document, `cloud`. `color`, `roughness`, `metallic`, `glow` (light it gives off; with `reach`, onto the meshes and points that near it; a `hidden` one lights them and is seen in none), `at`, `rotation`, `scale`, `hidden`. "
        "Steps name a `node`: place_to, turn_to, scale3_to, color3_to `to`; turn_through `keys`. place_through takes it through places one smooth way: `keys` [{\"at\", \"for\": seconds, or \"time\": from the step's start}, …]. "
        "A node's `at`, place_to's `to` and a key's `at` may be a point (`camera` says its form; no `lag`): held, it goes with what it names; to a point it arrives and stays; to a place it is let go where it was.",
        R"json("objects": [], "world": {"camera": {"at": [0, 1.5, 4], "look": [0, 0.5, 0], "fov": 40}, "light": [-0.5, -1, -0.4], "nodes": [{"id": "floor", "mesh": {"box": [6, 0.05, 6]}, "color": "#334"}, {"id": "lamp", "mesh": {"sphere": 0.2}, "color": "#ff8a3d", "glow": 5, "reach": 3, "at": [0, 1, 0]},
    {"id": "tin", "mesh": {"cylinder": {"radius": 0.3, "height": 0.6}}, "metallic": 1, "roughness": 0.3, "at": [1, 0.3, 0]}, {"id": "hill", "mesh": {"surface": {"y": "0.2*sin(3x)*cos(3z)"}}, "at": [-1, 0.2, 0]}, {"id": "frame", "mesh": {"axes": 0.5}}]},
  "program": {"do": "sequence", "items": [{"do": "place_to", "node": "lamp", "to": [0, 1.5, 0]}, {"do": "turn_to", "node": "tin", "to": {"axis": [0, 1, 0], "degrees": 90}}, {"do": "turn_through", "node": "tin", "keys": [[0, 0, 0, 1], {"axis": [1, 0, 0], "degrees": 60}]}, {"do": "scale3_to", "node": "lamp", "to": 2}, {"do": "color3_to", "node": "tin", "to": "#4c8"},
    {"do": "place_through", "node": "lamp", "keys": [{"at": [0.5, 2, 0], "for": 0.5}, {"at": [1, 1, 0.5], "for": 0.5}]}]})json"},
    FormatPart{"camera", "a camera that follows a node or a joint, glides through keys, is held by a hand, racks its focus",
        "The world's `camera` {\"at\", \"look\", \"fov\", \"roll\", \"focus\": a node or a point the lens is sharp at (points nearer and farther blur), \"aperture\", \"hand\": {\"amount\", \"rate\", \"seed\"}}. "
        "Steps: camera_to any of `at`, `look`, `fov`, `roll` (degrees, leaning right); camera_through `keys` [{\"at\", \"look\", \"fov\", \"roll\", \"for\" or \"time\"}, …] one smooth way from where it is, stopping at no key; camera_orbit `around` `radius` `from` `turn` `height`; camera_dolly `subject` `distance` `keep_framing`; "
        "camera_hand the small life of one held by hand: `amount` (world units; 0 puts it down), `rate` a second, `seed`; focus_to racks the focus `to` a node or a point, `aperture`. "
        "A point is [x, y, z] or follows: {\"node\", \"joint\": a figure's, \"plus\": [x, y, z], \"turned\", \"lag\": seconds}. `plus` is in the world's axes, with `turned` in the node's own (the joint's). "
        "A camera's `lag`: where it was that long before, smoothed, so it comes a little after. The camera is a function of the time: a sought moment is the one played.",
        R"json("objects": [], "world": {"camera": {"at": [0, 1.5, 4], "look": [0, 0.5, 0], "fov": 40}, "nodes": [{"id": "lamp", "mesh": {"sphere": 0.2}, "color": "#ff8a3d", "glow": 5, "at": [0, 1, 0]}, {"id": "tin", "mesh": {"box": [0.5, 0.5, 0.5]}, "at": [1, 0.3, 0]}]},
  "program": {"do": "sequence", "items": [{"do": "camera_to", "at": [3, 2, 3], "roll": 4}, {"do": "camera_orbit", "around": {"node": "tin"}, "radius": 4, "turn": 90, "height": 1}, {"do": "camera_dolly", "subject": [0, 1, 0], "distance": 1},
    {"do": "camera_hand", "amount": 0.03, "rate": 1.5}, {"do": "focus_to", "to": "lamp", "aperture": 0.02}, {"do": "camera_through", "keys": [{"at": [2, 2, 3], "look": {"node": "lamp", "plus": [0, 0.2, 0], "lag": 0.3}, "for": 1}, {"at": {"node": "tin", "plus": [0, 1, 3], "turned": true}, "fov": 50, "time": 2.5}]}]})json"},
    FormatPart{"cloud", "tens of thousands of points of light that flow from form to form",
        "A node's mesh `cloud`: `count`, `size`, `light` (each point's; they add up), `lamps` 0 … 1 (how much of the lamps' light it shows too; 0 for what is itself a light), `color` one, or two to eight it goes through (`along` [x, y, z]; upwards), `rim` 0 … 1 (its edge brighter than its face; 0.6), `vary` 0 … 1 (how unlike the points are; 0.5), `form`. A form: `sphere` r, `ball` r, `torus` [r, tube], `box` [w, h, d], `ring` [r, width], `surface` {\"y\", \"x\", \"z\"} (its `y` may name `t`, the seconds: \"0.1*sin(2x + t)\" goes on, \"0.5*exp(-(sqrt(x^2 + z^2) - 4t)^2)\" is a ring that widens), `text` words, `character` a node that has one: the points ride its skin. "
        "`flow_to` sends them to another `form`: `swirl` how far they swing out, `sweep` how much later the last sets out. `burst` throws them out `from` a node or a place, falling and going out: `speed` [mean, more or less], `gravity`, the `color` they glow; the next `flow_to` gathers them. `color3_to` lights and puts out a cloud. Through a `shutter` a fast point is a line of light.",
        R"json("objects": [], "world": {"camera": {"at": [0, 0, 4], "look": [0, 0, 0], "focus": [0, 0, 0], "aperture": 0.03}, "nodes": [{"id": "dust", "mesh": {"cloud": {"count": 3000, "size": 0.02, "light": 0.2, "color": ["#2b5cff", "#c04dff", "#ff7ad9"], "along": [1, 0.5, 0], "form": {"sphere": 1}}}}]},
  "program": {"do": "sequence", "items": [{"do": "flow_to", "node": "dust", "form": {"torus": [1, 0.3]}, "swirl": 2, "duration": 1.5}, {"do": "flow_to", "node": "dust", "form": {"text": {"text": "hi", "height": 1}}}, {"do": "flow_to", "node": "dust", "form": {"surface": {"y": "0.3*sin(2x + t + z)", "x": [-3, 3], "z": [-2, 2]}}},
    {"do": "flow_to", "node": "dust", "form": {"ball": 1}}, {"do": "flow_to", "node": "dust", "form": {"box": [1, 1, 1]}}, {"do": "flow_to", "node": "dust", "form": {"ring": [1, 0.2]}}, {"do": "burst", "node": "dust", "from": [1, 0, 0], "speed": [2.5, 1.5], "gravity": 2, "color": "#ff8a3d", "duration": 1.4}]})json"},
    FormatPart{"character", "a glTF's figure that walks, looks and reaches",
        "On a node whose mesh is a skinned `gltf`: `character` {\"clips\": [other glTF files beside the document whose clips play on this skeleton by its joints' names], "
        "\"plays\": clips [{\"clip\", \"start\", \"fade\", \"speed\", \"loop\"; on a part of the body over the rest: \"on\" a joint, \"mix\", \"until\"}] (carrying with the arms while the legs walk), "
        "\"goes\": [{\"to\": [x, z] of the ground, \"start\", \"gait\"}] (it walks there on its gait's own speed, feet kept where they come down; `gaits`: its clips that walk, jog, run, slow to fast; "
        "do not move a node that goes with `place_to`), "
        "\"hands\": [{\"hand\", \"curl\": 0 (open) … 1 (a fist), one number or thumb … pinky, \"start\", \"until\", \"fade\"}], "
        "\"breath\": how much it breathes and shifts its weight standing (1 for one that goes, else 0 unless said; {\"amount\", \"seed\"}), "
        "A node held goes with a hand: its `at` {\"node\": a character's node, \"joint\": \"hand_r\", \"plus\": [x, y, z], \"turned\": true}; `place_through` and `place_to` throw it, hand it on, set it down; a reach or a look may name it (a hand that ever holds it may not reach for it), \"turns\": [{\"joint\", \"keys\": [{\"time\", \"to\": a rotation}]}], \"looks\": [{\"name\", \"joint\", \"at\": a node or [x, y, z], \"joints\": how many turn with it, \"mix\": 0 … 1, \"start\", \"until\": from when to when, \"fade\": the seconds it is come to and left in}], \"reaches\": [{\"name\", \"joint\", \"to\": a node or [x, y, z], \"mix\", \"start\", \"until\", \"fade\"}]}. `document.character` tells the file's joints and clips, and the pose at a moment. "
        "The examples `character-reach`, `character-walk` and `throw-and-catch` are whole ones (`document.example`).",
        ""},
};

}  // namespace

std::span<const FormatPart> format_parts() noexcept { return parts; }

}  // namespace hanim::studio
