// hanim.document — an animation as a document an Agent (or a person) writes: its model, its reader and what it
// makes in an Engine (D-327: a package of its own, since its JSON and its drawing through mrender are not the core's).
//
// A document (`<name>.animation.xdef.json`) names its objects — shapes with a fill, a stroke, where they stand — and
// its program: steps (move, rotate, scale, fill, fade, morph, drop, pulse, shake, wobble, hanim's recipes) composed
// in sequences, parallels, staggers, waits and loops. `read` checks all of it and reports every problem where it is
// (a JSON pointer, or the line and column of a syntax error); `build` makes its objects in an Engine and the program
// hanim plays; `Cast` says which track draws each object and from when; `Recorder` records a moment of a playback
// into a display list, an object a node; `Stage` holds what is of the stage and not of an object: its view, its emitters,
// time turned back. Text, formulas, graphs and a 3D world are `Extensions` a host gives (hanim.studio gives them all);
// without them they are refused, each with its way out.
//
// An object may be what others' outlines make together (`combine`: united, one taken from another, what they share, what
// only one of them has), found at each moment from where and how those are then: a window cut by a disc that goes on
// moving. The outline keeps the others' curves; it is combined again only when one of them has changed.
//
// What is said by relation is found the same way, at every moment from the others: an object may stand where another does
// (`at` taken: a coordinate of an object's, or where a node of the world is seen), be a `line` between two of them, or the
// `trace` of the way one has gone. All of it is a host's extension (`links()`), as a formula's setting is: a page's player
// carries none of it.
//
//     auto document = hanim::document::read(text, {});              // or every problem
//     auto built = hanim::document::build(engine, *document, {});   // its objects and program
//
// Every moment is a pure function of the document and the time: the same numbers, the same pixels, in any order.
export module hanim.document;

import std;
import mlibs.geom;
export import hanim;
export import hanim.render.vector;
export import mrender.vector;

export namespace hanim::document {

// What is wrong, and where: a JSON pointer into the document ("/program/items/2/ease"),
// or "line L, column C" for a syntax error.
struct Problem {
    std::string where, text;
};
using Problems = std::vector<Problem>;
[[nodiscard]] std::string to_text(const Problems& problems);

// The module "hanim" as scripts import it (typescript/hanim.js), for a program that evaluates one where no workspace
// offers it (D-426).
[[nodiscard]] std::string_view typescript() noexcept;
[[nodiscard]] std::string_view typescript_types() noexcept;  // its declarations, for a type checker and an editor

enum class ShapeKind : std::uint8_t { rect, circle, ellipse, polygon, star, path, formula, graph, combine, line, trace, picture };
struct Document;
// A picture an object shows: a file beside the document (a PNG, JPEG or WebP, or a moving WebP or PNG), or another
// animation, drawn by the host at the size it is seen. It fills the object's box, centred, what sticks out cut off. At
// the object's moment t it shows its own moment `start + speed × t` (`speed` 0 holds one), held at its ends unless it loops.
struct PictureSpec {
    std::string file;
    std::shared_ptr<const Document> animation;
    double start = 0, speed = 1;
    bool loop = false;
};
// The moment of its own a picture shows at `time`, the picture `duration` long (infinite: it never ends).
[[nodiscard]] double picture_moment(const PictureSpec& picture, double time, double duration) noexcept;
// A graph's numbers along an axis: from, to, a tick every step.
struct GraphRange {
    double from = -5, to = 5, step = 1;
};
// A function drawn on a graph: y of x (hanim.math's function_of reads it), and its colour.
struct GraphFunction {
    std::string y;
    Rgba color{0.98f, 0.82f, 0.25f, 1};
};
struct GraphSpec {
    GraphRange x{-5, 5, 1}, y{-3, 3, 1};
    Vec2 size{400, 240};                   // the plane's box, from the object's origin (its top left)
    std::vector<GraphFunction> functions;
    bool grid = false;                     // a number plane's grid under the axes
};
// A shape about its object's origin, in pixels: a rectangle (size, corner
// radius), a circle (radius), an ellipse (radii), a polygon (points), a star
// (points, outer and inner radius), a path (SVG path data, its own coordinates);
// a formula (LaTeX, set by mlibs.text's math in Latin Modern Math, its origin the
// start of its baseline: a part a term, `shape.<address>`); a graph (axes or a
// number plane and functions of x, hanim.math's: parts `shape.axes…`, `shape.function.<k>`);
// a picture, about its middle as a rectangle is, filled with what its file or its animation shows (`PictureSpec`);
// or what other objects' outlines make together (`combine`), its origin where the first of them stands as written —
// `at` elsewhere sets it down there, the others staying where they are; a stroke between two places (`line`); or the way
// an object has gone since a moment (`trace`). A line and a trace lie where what they are found from does.
// Words set in a font of the host's, a line each. Read, they are outlines: a path about the middle of its line — or,
// split, an object a letter (a word), each about its own middle, which the text's steps move one after another (`each`).
struct TextSpec {
    enum class Split : std::uint8_t { none, letters, words };
    enum class Align : std::uint8_t { centre, left, right };
    std::string text;
    double size = 48, weight = 600, spacing = 0;  // pixels an em; 100 … 900; pixels after each letter
    Split split = Split::none;
    Align align = Align::centre;                  // which part of a line stands at the object's origin
    enum class Face : std::uint8_t { sans, mono };
    Face face = Face::sans;                       // mono: every letter as wide as the others (mlibs.text's pack)
};
struct TextPiece {
    std::string path;     // SVG path data about its own middle
    Vec2 at{};            // where that is, from the text's origin
    double baseline = 0;  // how far below its middle its baseline is
};
// A fill between colours, along a line or out from a centre, in the object's own coordinates.
struct GradientSpec {
    bool radial = false;
    Vec2 from{}, to{};  // linear: its ends; radial: its centre
    double radius = 1;
    std::vector<std::pair<double, Rgba>> stops;
};
// An end of a line: where an object or a node is, or a place [x, y] of the plane.
struct LineEnd {
    std::string name;  // empty: `at`
    Vec2 at{};
};
// The way something has gone: from a moment on, to now or to another moment (each a time or a marker's name). Of an
// object, its way on the plane; of a node of the world, its way in the world, seen by the camera as it is at the moment —
// a ribbon as wide as each of its places is near, in the colour its `stroke` says (which the object then has as its fill).
struct TraceSpec {
    std::string of;
    double from = 0;
    std::optional<double> until;
    std::string from_marker, until_marker;
    bool node = false;  // of a node: … as wide as `width` where it is as far as what the camera first looked at
    double width = 0;
};
struct ShapeSpec {
    ShapeKind kind = ShapeKind::rect;
    Vec2 size{};                // rect and picture: width, height; ellipse: the two radii
    double radius = 0;          // rect and picture: corner; circle and star: outer
    double inner = 0;           // star: inner radius
    int count = 5;              // star: its points
    std::vector<Vec2> points;   // polygon
    std::string data;           // path: SVG path data (one contour or several); formula: its LaTeX
    double font_size = 48;      // formula: pixels an em
    GraphSpec graph;            // graph
    PictureSpec picture;        // picture
    // combine: how, of which objects (two or more ids, `subtract` taking each later one from the first), whether those
    // are drawn too, and where the first of them stands as written.
    mlibs::geom::Combine how = mlibs::geom::Combine::unite;
    std::vector<std::string> of;
    bool keep = false;
    // Where the first of `of` stands (of a split text's piece: where the text does); whether the object says its own
    // `at`; its place in the document's `objects`.
    Vec2 origin{};
    bool placed = false;
    std::size_t written = 0;
    std::array<LineEnd, 2> ends{};  // line
    TraceSpec trace;                // trace
};
// Where an object's place is taken from, at every moment.
struct Taken {
    std::string node;  // both coordinates: where this node of the world is seen through the camera
    double size = 0;   // … and how much as near as it is it is (0: as written; 1: as a thing in space)
    // x, y: whose coordinate (an object's or a node's id; empty: its own), and which of its two.
    std::array<std::string, 2> of{};
    std::array<std::uint8_t, 2> axis{0, 1};
    Vec2 plus{};
    [[nodiscard]] bool takes(std::size_t coordinate) const noexcept { return !node.empty() || !of[coordinate].empty(); }
};
struct ObjectSpec {
    std::string id;
    ShapeSpec shape;
    std::optional<Rgba> fill;   // of a gradient, its first colour
    std::optional<GradientSpec> gradient;
    std::optional<PartStroke> stroke;
    std::optional<GradientSpec> stroke_gradient;  // the stroke between colours; its colour, the first
    std::optional<Taken> taken;  // its place, or a coordinate of it, another's at every moment
    Vec2 at{};                  // where its origin stands
    double rotation = 0;        // radians
    Vec2 scale{1, 1};
    bool hidden = false;        // drawn only from its first step's beginning to its last's end (a morph's target: never)
    bool pinned = false;        // the view does not move it (`view_to`): a caption, a frame
    double glow = 0, reach = 0;  // a lamp: how strongly its colour lights what the plane shows within `reach` pixels, and the air
    std::string inside;         // drawn only where that object's outline is at the moment (a split text: its letters)
};
// Particles that are only seen (hanim's Emitter, in the stage's pixels: sizes, speeds, gravity), thrown from a place or
// from an object as it moves. Those alive at a moment are found from that moment alone.
struct EmitterSpec {
    std::string id;
    Emitter emitter;          // its `start` from `marker` on, where one is named; its places in x and y
    std::string on, marker, under;  // the object it is carried by; the marker it starts at; the object it is drawn under
    std::optional<double> until;  // none of it is seen from here on: they fade over the half second before
    bool light = true;        // added to what is behind it, as light is; or laid over it
    bool pinned = false;
};
// What the stage is seen through, applied to each frame whole by a host that draws pictures (hanim.studio): light above a
// threshold spread to what is near, and the time a frame's film is exposed (a frame lasts 1/rate).
struct LookSpec {
    double bloom_threshold = 0.8, bloom_radius = 0, bloom_strength = 0.6;  // a radius in pixels; 0: none
    double exposure = 1;
    std::optional<Shutter> shutter;
    bool counted = false;     // the shutter's samples are as many as written; not: as many as what moves needs, from them up
    double rate = 60;
    double vignette = 0;      // how much darker the corners are (0 … 1)
    // The grade: light from dark, how much of the colour stays, a colour for the dark and one for the light; and the grain.
    double contrast = 1, saturation = 1;
    Rgba shadows{1, 1, 1, 1}, lights{1, 1, 1, 1};
    double grain = 0;
    double haze = 0;          // how much of the lamps' light the air shows (0: clear)
    double fade = 0;          // the world's: how far beyond what the camera looks at things are down to a third (0: never)
};

enum class StepKind : std::uint8_t {
    sequence, parallel, stagger, wait, loop, marker,
    move_to, move_by, rotate_to, rotate_by, scale_to, scale_by, fill_to, fade_to,
    morph, drop, pulse, shake, wobble,
    // hanim's recipe library (anim::): entrances, exits, cues, idle loops, moves
    fade_in, rise_in, sink_in, slide_in, settle_in, pop_in, zoom_in, spin_in, unfold_in, write_in, drop_in,
    fade_out, rise_out, sink_out, slide_out, settle_out, pop_out, zoom_out, spin_out, fold_out, unwrite,
    bounce, flash, heartbeat, rubber_band, swing, tada, nudge,
    bob, breathe, spin, sway, orbit, blink,
    arc_to, swap, reorder, turn,
    // the world's nodes (3D): placed, turned (to a rotation, or through keys by squad), scaled, coloured; the camera
    place_to, turn_to, turn_through, scale3_to, color3_to, camera_to, camera_orbit, camera_dolly, camera_through, camera_hand, focus_to, place_through, flow_to, burst,
    // the stage: what of the plane is seen; time turned back for all that no later step moves
    view_to, rewind
};
[[nodiscard]] std::string_view step_name(StepKind kind) noexcept;
// Where the points of a cloud are: on a solid's surface, on a function's, in a ring, along words, on a character as it
// moves. Point k of one form flows to point k of another.
struct FormSpec {
    enum class Kind : std::uint8_t { sphere, ball, torus, box, ring, surface, text, character } kind = Kind::sphere;
    double radius = 1, tube = 0.35;       // sphere, ball, ring, torus; a torus's tube, a ring's width
    Vec3 size{1, 1, 1};                   // box: its sides; text: its height in y
    std::string data;                     // surface: y of x and z; text: the words; character: its node
    GraphRange x{-1, 1, 0}, z{-1, 1, 0};  // surface's ranges
};
// Where, in a document's world: a place said, or a node's — a joint's of its character — as it is at the moment with
// `plus` added: in the world's axes, or with `turned` in the node's own (the joint's). What a camera is at or looks at,
// where a node is held and where it goes. A camera's may `lag`: it comes so many seconds after, smoothed; a function of
// the time all the same.
struct WorldPoint {
    Vec3 plus{};
    std::string node, joint;  // no node: the place `plus`
    bool turned = false;
    double lag = 0;
    std::string where;        // its JSON pointer, for what is said about it
};
// What is asked of a camera at one time (of a node: the point `at`): what is not said stays as it was.
struct MoveKey {
    std::optional<WorldPoint> at, look;
    std::optional<double> field_of_view, roll;  // radians
    double time = 0;                            // a way's: seconds from its step's start
};
// The words of a camera's step, of the world's first camera, and of a node that is held or sent to a point.
struct MoveWords {
    std::vector<MoveKey> keys;  // camera_to, the world's camera and a node's point: one; the ways through: two or more
    std::optional<WorldPoint> focus;  // what the lens is sharp at
    std::optional<double> aperture;    // how wide it is open (world units)
    WorldPoint subject;               // an orbit's `around`, a dolly's `subject`
    double amount = 0, rate = 1;       // a hand's: how far it wanders (world units) and how often a second
    std::uint64_t seed = 1;
};
struct StepSpec {
    StepKind kind = StepKind::sequence;
    std::string where;                 // its JSON pointer, for what is said about it
    std::string object, into, name;    // the object; morph's target; a marker's name
    Vec2 vector{};                     // to / by (a point, a scale, an amplitude)
    double number = 0;                 // radians, opacity, a pulse's factor
    std::optional<Rgba> color;
    std::optional<seconds> duration;   // its own, when it says
    std::optional<Ease> ease;
    std::optional<SpringParams> spring;
    std::vector<StepSpec> items;       // sequence, parallel, stagger; loop's one
    double count = std::numeric_limits<double>::infinity();  // loop
    bool alternate = false;            // loop
    seconds step{0.1};                 // stagger, reorder
    anim::DropOptions drop;
    seconds period{1};                 // an idle loop's course
    std::string with;                  // swap's other object
    std::vector<std::string> objects;  // reorder's
    std::vector<Vec2> offsets;         // reorder's, one an object
    // The world's steps: the node; a place, a factor or a subject; a rotation; turn_through's keys; the camera's
    // numbers (an orbit's radius, its start and turn in radians, its height; a dolly's distance).
    std::string node;
    Vec3 point{};
    Rotation turn{};
    std::vector<Rotation> turns;
    double radius = 3, from = 0, around = 6.283185307179586, height = 0, distance = 1;
    bool keep_framing = false;
    std::shared_ptr<const MoveWords> moves;  // the camera's steps', and a node's steps to points
    // flow_to's form, how far the points swing out on their way and how much later the last sets out than the first (of
    // the duration); view_to's turn is `number`, its zoom `radius`; rewind's `name` is a marker, or `from` the moment.
    FormSpec form;
    double swirl = 0, sweep = 0.4;
    // burst: the points thrown out from `point`, or from the node named `with`, so fast (and by how much each may differ),
    // pulled down by so much a second, glowing `color` as they go out.
    double speed = 2.5, spread = 1.5, gravity = 2;
};
// The world (a 3D stage behind the plane's objects): its nodes' meshes made by code or read from a glTF file beside
// the document, each placed (a rotation as a quaternion [x, y, z, w]), coloured and lit; a camera and a sun.
enum class MeshKind : std::uint8_t { box, sphere, cylinder, plate, surface, axes, gltf, cloud };
// Points of light: so many, so large, on a form; their colours from one to the other by their height on it.
struct CloudSpec {
    std::uint32_t count = 20000;
    double size = 0.012;          // across, in the world's units
    std::vector<Rgba> colors{{0.25f, 0.55f, 1, 1}, {1, 0.45f, 0.7f, 1}};  // through these, from one side of it to the other
    Vec3 along{0, 1, 0};          // … which way: upwards
    double light = 1;             // how bright each is (points add up)
    double rim = 0.6;             // how much of that light is where the form turns away from the eye (0: as bright all over)
    double vary = 0.5;            // how unlike one another they are, in size and in light (0: all alike)
    double lamps = 1;             // how much of the lamps' light they show beside their own (0: what is itself a light)
    std::uint64_t seed = 1;
    FormSpec form;
};
struct MeshSpec {
    MeshKind kind = MeshKind::box;
    Vec3 size{1, 1, 1};           // box: its sides
    double radius = 0.5;          // sphere, cylinder
    double height = 1;            // cylinder
    double length = 1.5;          // axes: each rod from −length to +length
    // plate: the outline in `data` (SVG path data, y down) given a thickness, its back at z = 0: how large one of the
    // outline's units is in the world, and which place of the outline stands at the node's.
    double thickness = 0.1, unit = 1;
    Vec2 origin{};
    std::string data;             // surface: y of x and z (`0.3*sin(2x)*cos(2y)`, y reads as z); gltf: the file, beside the document
    GraphRange x{-1, 1, 0}, z{-1, 1, 0};  // surface's ranges
    int cells = 32;               // surface's quads along each side
    CloudSpec cloud;
};
// What the character in a node's glTF file does (hanim.skeleton's `Performance`, by the file's names): its clips one
// after another — other files' too, by their joints' names — and some on a part of its body over them; where it goes on
// which gaits; joints turned beyond what plays by keys; what it looks at and what its limbs reach for — other nodes, or
// places in the world. Times are the document's; the pose at one is a function of it, so a moment is sought as played.
struct CharacterSpec {
    struct Play {
        std::string clip;
        double start = 0, speed = 1, fade = 0.3;  // a clip's start, how fast, the seconds it is gone over to in
        bool loop = true;
        std::string on;                      // a joint: on it and what hangs on it alone, over the rest (empty: all of it)
        double mix = 1;
        std::optional<double> until;         // from when it is left (a part's)
    };
    // From `start` it goes to a place of the ground [x, z] on a gait (a clip of `gaits`; empty: the first).
    struct Go {
        double start = 0;
        Vec2 to{};
        std::string gait;
    };
    struct Key {
        double time = 0;
        Rotation to{};
        std::string ease;  // to the next key (empty: linear)
    };
    struct Turn {
        std::string joint;
        std::vector<Key> keys;
    };
    // Where something is asked to be or to look: a node, or a place.
    struct Goal {
        std::string node;  // empty: `at`
        Vec3 at{};
    };
    struct Look {
        std::string name, joint;
        int joints = 2;                     // how many turn, the one that looks among them
        Goal at;
        double mix = 1, most = 1.2217304763960306;  // radians (the document says degrees: 70)
        Vec3 facing{0, 0, 1};               // which way it looks at rest, in the file's space
        std::optional<double> start, until;  // from when, and until when (none: always)
        double fade = 0.4;                   // the seconds it is come to and left in
    };
    struct Reach {
        std::string name, joint;
        int joints = 2;                     // how many above it turn: 2, a limb
        Goal to;
        double mix = 1;
        Vec3 pole{0, 0, 1};                 // which way a straight limb bends, in the file's space
        std::optional<double> start, until;  // from when, and until when (none: always)
        double fade = 0.4;                   // the seconds it is come to and left in
    };
    // A hand's fingers curled, 0 (open) to 1 (a fist): thumb, index, middle, ring, pinky.
    struct Hand {
        std::string hand;
        std::array<double, 5> curl{};
        std::optional<double> start, until;
        double fade = 0.3;
    };
    // Breathing and shifting its weight where it stands (by default when it goes; none otherwise).
    struct Breath {
        double amount = 1;
        std::uint64_t seed = 1;
    };
    std::vector<Hand> hands;
    std::optional<Breath> breath;
    std::vector<std::string> clips;          // other glTF files beside the document whose clips play on this skeleton
    std::vector<Play> plays;
    std::vector<std::string> gaits;          // clips that walk, jog, run (none: the clips so named)
    std::vector<Go> goes;                    // where it goes; none: it stays at the node
    std::array<std::string, 2> feet{};       // the ankles (empty: foot_l and foot_r)
    std::vector<Turn> turns;
    std::vector<Look> looks;
    std::vector<Reach> reaches;
};
struct NodeSpec {
    std::string id;
    std::optional<WorldPoint> held;  // its `at` is a node's (or a joint's) place: it goes with it; its turn and size its own
    MeshSpec mesh;
    std::optional<CharacterSpec> character;  // of a glTF with a skeleton
    Rgba color{0.8f, 0.8f, 0.8f, 1};
    double roughness = 0.6, metallic = 0;
    double glow = 0;              // light of its colour it gives off, whatever falls on it (above 1 it blooms)
    double reach = 0;             // … and how far that light falls on what is near it: meshes, points, the air (0: on nothing)
    bool hidden = false;          // moved, posed and not drawn: a character a cloud is on
    Vec3 at{};
    Rotation rotation{};
    Vec3 scale{1, 1, 1};
};
struct WorldSpec {
    // The camera at the start: where it is, what it looks at, how wide, what its lens is sharp at (points nearer and farther
    // spread as they do in a lens), a hand that holds it. None: at [0, 1.6, 4] looking at [0, 0, 0], sharp all over.
    std::shared_ptr<const MoveWords> camera;
    // The sun: the way its light goes, its colour and how strong; and the light that comes from everywhere.
    Vec3 light{-0.4, -1, -0.3};
    Rgba light_color{1, 1, 1, 1};
    double light_strength = 1;
    std::optional<Rgba> ambient;
    bool shadows = false;                       // what stands between a light and a surface keeps the light from it
    bool reflections = false;                   // a smooth surface shows the meshes about it
    std::vector<NodeSpec> nodes;
};
class Linked;          // what a stage finds from others (below)
struct LinkContext;    // what it is found from
using Linking = std::function<std::expected<std::shared_ptr<Linked>, std::vector<Problem>>(const LinkContext&)>;

struct Document {
    int version = 1;
    double width = 480, height = 320;  // the stage, in pixels
    Rgba background{0.06f, 0.07f, 0.1f, 1};
    std::optional<Rgba> edges;         // the background goes to this from the middle out to the corners
    std::optional<WorldSpec> world;
    std::filesystem::path directory;   // where files it names are (a glTF), set by whoever read it from a file
    std::vector<ObjectSpec> objects;   // a text split into letters is an object each: `<id>.<number>`
    std::vector<EmitterSpec> emitters;
    LookSpec look;
    StepSpec program;
    Linking linking;  // of a document with relations: its reader's extension, which its stage asks
    // … and what that reader found, an object each (empty: nothing is found from any): held where it stands, for what is
    // found from it; not drawn itself, a combination standing for it or being hidden.
    std::vector<char> held, stood_for;
    // … and of an `inside`, the objects whose outlines together it is drawn in (empty: all of it), an object each.
    std::vector<std::vector<std::size_t>> insides;
};
// Where a place of the world is seen from the camera at a moment: in the stage's pixels; how far ahead of the eye; how far
// ahead what the camera first looked at is (what a size is told against); whether it is in front at all.
struct Sight {
    Vec2 at{};
    double depth = 1, first = 1;
    bool seen = true;
};
// What a host with a camera tells of its world: where a node is at a moment, and where a place is seen from the camera of
// a moment. Asking may move the playback.
struct Sights {
    std::function<std::expected<Vec3, std::string>(std::string_view node, double moment)> place;
    std::function<std::expected<Sight, std::string>(Vec3 point, double moment)> see;
    [[nodiscard]] explicit operator bool() const noexcept { return place && see; }
};

// What is found from other things (`combine`, a `line`, a `trace`, a taken `at`), as a host reads, checks and finds it —
// `links()`, an extension like a formula's setting. Without it these are refused, and none of their code is carried.
struct Links {
    // The words of a shape — `kind`: combine, line or trace —, and what is wrong with them.
    std::function<Problems(std::string_view kind, std::string_view json, const std::string& where, ShapeSpec& shape)> shape;
    // The words of an `at` taken from others: what is taken into `taken`, the numbers written beside it into `at`.
    std::function<Problems(std::string_view json, const std::string& where, Taken& taken, Vec2& at)> at;
    // The whole document: what each names is there, none is found from itself, nothing moves what is taken.
    std::function<Problems(Document& document)> check;
    Linking make;
};
[[nodiscard]] Links links();
// The objects a name of a combination's `of` stands for: the one of that id, or a split text's letters or words.
[[nodiscard]] std::vector<std::size_t> objects_of(const std::vector<ObjectSpec>& objects, std::string_view name);
// The names of what an object is found from (a combination's parts, a line's ends, what a trace is of, whose coordinates
// it takes): objects', and nodes' of the world where a line or a coordinate names one.
[[nodiscard]] std::vector<std::string> found_from(const ObjectSpec& object);

struct Extensions;
// The document in `text`, checked whole: every problem, each where it is. A formula, a graph's function and a
// surface are read by `extensions` (hanim.studio's); a reader without them refuses those, each with the way out.
[[nodiscard]] std::expected<Document, Problems> read(std::string_view text, const Extensions& extensions);

// A variant of a document (Part 2 H: alternatives a person picks from by
// looking): the document with one value changed, read again whole.
struct Variant {
    std::string value;  // the value set, as JSON (empty: the document as written)
    std::string text;   // the variant's document
    std::expected<Document, Problems> document;
};
// `text` as written, then once with each of `values` (JSON text) at `where` —
// a JSON pointer to a value, or to a key its object does not have yet. A
// variant the reader refuses carries its problems; a pointer to nowhere or a
// value that is not JSON refuses them all.
[[nodiscard]] std::expected<std::vector<Variant>, Problems> vary(std::string_view text, std::string_view where,
                                                                 std::span<const std::string> values, const Extensions& extensions);

// What a host adds to a document's reading and making: formulas (LaTeX set in a math font), graphs (functions of x
// on axes), and a 3D world behind the plane. Each one absent refuses what needs it, with its way out.
struct World {
    ObjectRef object;            // the object whose parts are the world's nodes (the steps of the world move them)
    std::vector<Program> start;  // played first, at once: each node at its rest
};
// What reads a document's `world` and the steps that move in it, one for each document read: a host's with a 3D scene
// (`world_reader`). It keeps what it read of the world to read the steps against; what is wrong goes into `problems`.
struct WorldReader {
    // The world written at `where`.
    std::function<std::optional<WorldSpec>(std::string_view json, const std::string& where, Problems& problems)> world;
    // A step of the world's (`place_to`, …, `camera_to`, `flow_to`, `burst`) written at `where`, into `step`.
    std::function<void(std::string_view json, const std::string& where, StepSpec& step, Problems& problems)> step;
};
// `host`: the fonts and functions a world's words and surfaces are read with; it outlives the reader.
[[nodiscard]] WorldReader world_reader(const Extensions& host);
struct Extensions {
    // A world and the steps that move in it: read by a host with a 3D scene (`world_reader`). A page's player has none,
    // refuses a document with a world, and carries none of that reading.
    std::function<WorldReader(const Extensions& host)> reads_world;
    // Reading: the reason a formula's LaTeX, a graph's function of x or a surface's function of x and z does not
    // read (nothing: it reads).
    std::function<std::optional<std::string>(std::string_view latex)> formula_reads;
    std::function<std::optional<std::string>(std::string_view function)> function_reads;
    std::function<std::optional<std::string>(std::string_view function, bool moves)> surface_reads;  // `moves`: it may name t
    // A text's outlines: a piece whole, or one a letter or a word.
    std::function<std::expected<std::vector<TextPiece>, std::string>(const TextSpec& spec)> text;
    // Making: a formula's object and a graph's (many parts, the root `shape`); two formulas a morph pairs, made as
    // their match (the same parts at both ends) — a refusal's `where` is `from` or `into` (that object's shape) or
    // empty (the morph step).
    std::function<std::expected<ObjectDescription, std::string>(const ObjectSpec& spec)> formula;
    std::function<std::expected<ObjectDescription, std::string>(const ObjectSpec& spec)> graph;
    std::function<std::expected<std::pair<ObjectDescription, ObjectDescription>, Problem>(const ObjectSpec& from, const ObjectSpec& into)> formulas;
    // The world, made in the engine once the plane's objects are.
    std::function<std::expected<World, Problems>(Engine& engine, const Document& document)> world;
    Links links;
    bool pictures = false;  // the host draws pictures (Recorder::show); without it they are refused
};
// The paint that fills a picture's box `box` (about the object's origin) with an image of `width` × `height` pixels:
// centred, as large as covers it, what sticks out cut by the box's outline.
[[nodiscard]] mrender::Paint picture_paint(mrender::ImageRef image, int width, int height, Vec2 box);

// A document made in an Engine: its objects (in the document's order), the world's object when it has one, and
// the program — what stands still held where it is, the steps under their JSON pointers (hanim::labelled) — with
// the limits it needs (a generated scene of hundreds of objects gets them in proportion).
struct Built {
    std::vector<ObjectRef> refs;
    std::optional<ObjectRef> world;
    Program program;
    ProgramLimits limits;
};
[[nodiscard]] std::expected<Built, Problems> build(Engine& engine, const Document& document, const Extensions& extensions);

// How much of an object is seen, whole: its fill, its stroke and its parts as one picture (`fade_to`; what an exit leaves
// at 0 and an entrance puts back to 1). It holds through every step that says nothing of it, a morph too; a recipe's own
// fade is beside it.
inline constexpr ch::Channel<double> object_opacity = ch::define<double>("object.opacity", 1);
[[nodiscard]] double seen_of(const FrameView& frame);
// What a prepared document draws: each object's track (none: it stands still unanimated), and from when it is on
// the stage — an object whose first step is an entrance is not there before that entrance begins.
struct Cast {
    std::vector<std::optional<std::size_t>> track_of;
    std::vector<double> enters_at;
    std::vector<char> stood_for;  // not drawn itself: a combination it is part of stands for it
    // Of a `hidden` one a step moves: from when its first step begins to when its last ends, when alone it is seen.
    std::vector<std::pair<double, double>> seen_between;
    [[nodiscard]] static Cast of(const Document& document, std::span<const ObjectRef> refs, const PreparedProgram& plan);
    [[nodiscard]] bool on_stage(std::size_t index, seconds time) const noexcept { return time.count() >= enters_at[index]; }
    [[nodiscard]] bool drawn(std::size_t index) const noexcept { return !stood_for[index]; }
    // Whether it is seen at a moment: on the stage, and a `hidden` one between its steps' beginning and end.
    [[nodiscard]] bool seen_at(std::size_t index, seconds time) const noexcept {
        return on_stage(index, time) && time.count() >= seen_between[index].first - 1e-9 && time.count() <= seen_between[index].second + 1e-9;
    }
};

// What is of the stage and not of one object: the view of the plane, the emitters, and time turned back — each a function
// of time alone.
class Stage {
public:
    using Seek = std::function<std::expected<void, std::string>(seconds)>;
    // Of a document prepared and played: `seek` puts the playback at a moment (an emitter carried by an object is told
    // where the object was); `sights`, of a host with a world, says where its nodes are seen. Error: a marker nothing sets.
    [[nodiscard]] static std::expected<Stage, Problems> of(const Document& document, std::span<const ObjectRef> refs, const PreparedProgram& plan,
                                                           Engine& engine, PlaybackRef playback, const Seek& seek, const Sights& sights = {});

    Cast cast;
    // The moment of the program that what no later step moves is at (`time`, until a `rewind`).
    [[nodiscard]] double turned_back(double time) const noexcept;
    // Whether time goes on for an object: a step after the first `rewind` moves it.
    [[nodiscard]] bool goes_on(std::size_t object) const noexcept { return rewinds_.empty() || goes_on_[object]; }
    [[nodiscard]] bool rewinds() const noexcept { return !rewinds_.empty(); }
    // The view at a moment of the program: from the plane to the stage.
    [[nodiscard]] mlibs::geom::Affine view(double time) const noexcept;
    // The moment an object is seen at, at `time` of the program.
    [[nodiscard]] double moment_of(std::size_t object, double time) const noexcept { return goes_on(object) ? time : turned_back(time); }
    // An object's frame at `time` of the program: as its track has it, its outline and place those its relations make them
    // where it has any (or has become one by a morph). The playback is at `at` (none: not known) and is left at the
    // object's moment; the frame borrows the engine and the stage until the next call of either. No allocation when nothing
    // a combination is made of has changed.
    [[nodiscard]] std::expected<EngineFrame, std::string> frame(Engine& engine, PlaybackRef playback, std::size_t object, double time, const Seek& seek,
                                                                std::optional<double>& at) const;
    // How many times outlines have been combined since the stage was made.
    [[nodiscard]] std::size_t combined() const noexcept;

private:
    friend class Recorder;
    struct Pose {
        Vec2 at{};
        double zoom = 1, turn = 0;
    };
    struct View {
        double start = 0, duration = 0;
        Ease ease;
        Pose from, to;
        [[nodiscard]] Pose value(double time) const noexcept;
    };
    struct Rewind {
        double start = 0, duration = 0, from = 0, to = 0;
        Ease ease;
    };
    struct Source {
        EmitterSpec spec;
        std::optional<std::size_t> under;  // the object it is drawn before
        Vec2 stands{};                     // on an object no step moves: where that stands
        // On one that a step moves: it, and where it was at steps `rate` a second from 0 to `last_step`, as many as a
        // grain can live, each found when first asked for and kept by its step's number.
        std::optional<std::size_t> carrier{};
        double rate = 120, last_step = 0;
        mutable std::vector<std::pair<std::int64_t, Vec2>> carried{};
    };
    [[nodiscard]] Pose pose(double time) const noexcept;
    // Where a source's carrier was at `time`, between the two steps about it.
    [[nodiscard]] std::expected<Vec2, std::string> born_at(Engine& engine, PlaybackRef playback, const Source& source, double time, const Seek& seek, std::optional<double>& at) const;
    [[nodiscard]] std::expected<void, std::string> draw(Engine& engine, PlaybackRef playback, const Source& source, double time, const Seek& seek, std::optional<double>& at,
                                                        mrender::DisplayList& list, std::vector<EmittedParticle>& seen) const;

    Vec2 middle_{};
    std::vector<View> views_;
    std::vector<Rewind> rewinds_;
    std::vector<char> goes_on_;
    std::vector<std::vector<std::size_t>> insides_;  // Document::insides
    std::vector<char> unpainted_;                    // an object written with no paint: drawn once it has some
    std::vector<Source> sources_;
    // How each segment is filled where a colour is not all of it: from one fill to another (a morph's), or one throughout.
    struct Filled {
        GradientSpec from, to;
    };
    std::map<std::size_t, Filled> fills_;
    std::vector<char> pinned_;
    std::map<std::size_t, Filled> strokes_;  // … and how it is stroked, likewise
    std::shared_ptr<Linked> linked_;        // none: nothing is found from others
};

// A playback's moment recorded into a display list: the objects on the stage in the document's order (its z order),
// each a node (its index from 1, so the object-id buffer, and a pixel, says which object drew it), the emitters where
// they are drawn; each segment bound once and kept. The playback is put where it is read by `seek`.
class Recorder {
public:
    // Where the moment last recorded has an object on the stage, and the colour (its opacity in it; a gradient's, the
    // middle of its colours) and size it has there.
    struct Shown {
        std::size_t object = 0;
        Vec2        at{};
        Rgba        color{};
        double      scale = 1;
    };
    [[nodiscard]] std::span<const Shown> shown() const noexcept { return shown_; }
    [[nodiscard]] std::expected<void, std::string> record(Engine& engine, PlaybackRef playback, const Stage& stage, seconds time, const Stage::Seek& seek,
                                                          mrender::DisplayList& list);
    // The same into the list `into` has for each object by its place, and for the emitters between (none), asked in the
    // order they are drawn: what a picture made of light lays one by one (an object that gives off light) has its own.
    using Into = std::function<mrender::DisplayList&(std::optional<std::size_t> object)>;
    [[nodiscard]] std::expected<void, std::string> record(Engine& engine, PlaybackRef playback, const Stage& stage, seconds time, const Stage::Seek& seek, const Into& into);
    // What fills object `object`'s outline from here on (a picture's image, `picture_paint`); a picture shown nothing
    // is not filled. The same paint again changes nothing.
    void show(std::size_t object, const mrender::Paint& paint);

private:
    // Each segment's binding, and whose it is.
    std::map<std::size_t, std::pair<std::size_t, vector_render::PreparedVector>> bindings_;
    std::map<std::size_t, mrender::Paint> shows_;
    mrender::Path clip_;  // the outline an object is drawn inside, on the stage
    mrender::DisplayList recording_;
    std::vector<mlibs::geom::Affine> world_;
    std::vector<float> parameters_;
    std::vector<mlibs::geom::Rect> layers_;
    std::vector<EmittedParticle> seen_;
    std::vector<Shown> shown_;
};

// A document played: made in an Engine of its own and held paused, any moment of it recorded in any order, the same
// each time. What a page shows is one of these; the studio, whose every call is decided and kept, drives its own.
class Player {
public:
    [[nodiscard]] static std::expected<Player, Problems> open(Document document, const Extensions& extensions = {});

    [[nodiscard]] const Document& document() const noexcept { return document_; }
    [[nodiscard]] const PreparedProgram& plan() const noexcept { return plan_; }
    // How long it plays (infinite for a loop without a count).
    [[nodiscard]] seconds duration() const noexcept { return plan_.duration(); }
    // The stage at `time` (held at the program's ends) into `list`, in the document's own size.
    [[nodiscard]] std::expected<void, std::string> record(seconds time, mrender::DisplayList& list);
    // How many times outlines have been combined since it was opened.
    [[nodiscard]] std::size_t combined() const noexcept { return stage_.combined(); }

private:
    [[nodiscard]] std::expected<void, std::string> seek(seconds time);
    Player(Document document, Engine engine) : document_(std::move(document)), engine_(std::move(engine)) {}
    Document document_;
    Engine engine_;
    PreparedProgram plan_;
    PlaybackRef playback_;
    Stage stage_;
    Recorder recorder_;
};

}  // namespace hanim::document

namespace hanim::document {
// What a stage whose document has relations finds from them: made with it (Links::make), and asked for a frame. Asked
// through this, so that a program which gives no `links()` carries none of it.
struct LinkContext {
    const Document& document;
    const PreparedProgram& plan;
    Engine& engine;
    PlaybackRef playback;
    const Stage& stage;
    const Stage::Seek& seek;
    const Sights& sights;
};
class Linked {
public:
    virtual ~Linked() = default;
    [[nodiscard]] virtual std::expected<EngineFrame, std::string> frame(const Stage& stage, Engine& engine, PlaybackRef playback, std::size_t object, double time,
                                                                        const Stage::Seek& seek, std::optional<double>& at) = 0;
    [[nodiscard]] virtual std::size_t combined() const noexcept = 0;
};
}  // namespace hanim::document
