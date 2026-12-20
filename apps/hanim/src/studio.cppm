// hanim.studio — animation as a document an Agent (or a person) writes, and
// the tool that checks, samples and renders it without a GUI (convergence
// plan M4: the animation tool's CLI).
//
// A document (`<name>.animation.xdef.json`) names its objects — shapes with a
// fill, a stroke, where they stand — and its program: steps (move, rotate,
// scale, fill, fade, morph, drop, pulse, shake, wobble) composed in
// sequences, parallels, staggers, waits and loops. `read` checks all of it
// and reports every problem where it is (a JSON pointer, or the line and
// column of a syntax error); `build` makes the objects in a host's Engine and
// the program hanim plays. `Studio` operates it through hanim.control (each
// call admitted by meng.agent.control, recorded) and draws any moment with the
// shared renderer (hanim.render.vector into mrender's CPU raster); `state`
// says where every object is and what it covers, so a check needs no pixels.
//
//     auto document = hanim::studio::read(text);          // or every problem
//     auto studio = hanim::studio::Studio::open(*document);
//     studio->render(seconds(0.5), surface);              // pixels at 0.5 s
//     studio->state(seconds(0.5));                        // positions, bounds
export module hanim.studio;

import std;
export import hanim;
export import hanim.control;
export import hanim.render.vector;
export import mrender.raster;
export import meng.agent.control;
export import meng.agent;
export import :catalog;
export import :edit;
export import :sources;
import mlibs.rhi;

export namespace hanim::studio {

// What is wrong, and where: a JSON pointer into the document ("/program/items/2/ease"),
// or "line L, column C" for a syntax error.
struct Problem {
    std::string where, text;
};
using Problems = std::vector<Problem>;
[[nodiscard]] std::string to_text(const Problems& problems);

enum class ShapeKind : std::uint8_t { rect, circle, ellipse, polygon, star, path, formula, graph };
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
// number plane and functions of x, hanim.math's: parts `shape.axes…`, `shape.function.<k>`).
struct ShapeSpec {
    ShapeKind kind = ShapeKind::rect;
    Vec2 size{};                // rect: width, height; ellipse: the two radii
    double radius = 0;          // rect: corner; circle and star: outer
    double inner = 0;           // star: inner radius
    int count = 5;              // star: its points
    std::vector<Vec2> points;   // polygon
    std::string data;           // path: SVG path data (one contour or several); formula: its LaTeX
    double font_size = 48;      // formula: pixels an em
    GraphSpec graph;            // graph
};
struct ObjectSpec {
    std::string id;
    ShapeSpec shape;
    std::optional<Rgba> fill;
    std::optional<PartStroke> stroke;
    Vec2 at{};                  // where its origin stands
    double rotation = 0;        // radians
    Vec2 scale{1, 1};
    bool hidden = false;        // drawn only while animated (a morph's target)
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
    arc_to, swap, reorder,
    // the world's nodes (3D): placed, turned (to a rotation, or through keys by squad), scaled, coloured; the camera
    place_to, turn_to, turn_through, scale3_to, color3_to, camera_orbit, camera_dolly, camera_look
};
[[nodiscard]] std::string_view step_name(StepKind kind) noexcept;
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
};
// The world (a 3D stage behind the plane's objects): its nodes' meshes made by code or read from a glTF file beside
// the document, each placed (a rotation as a quaternion [x, y, z, w]), coloured and lit; a camera and a sun.
enum class MeshKind : std::uint8_t { box, sphere, cylinder, surface, axes, gltf };
struct MeshSpec {
    MeshKind kind = MeshKind::box;
    Vec3 size{1, 1, 1};           // box: its sides
    double radius = 0.5;          // sphere, cylinder
    double height = 1;            // cylinder
    double length = 1.5;          // axes: each rod from −length to +length
    std::string data;             // surface: y of x and z (`0.3*sin(2x)*cos(2y)`, y reads as z); gltf: the file, beside the document
    GraphRange x{-1, 1, 0}, z{-1, 1, 0};  // surface's ranges
    int cells = 32;               // surface's quads along each side
};
struct NodeSpec {
    std::string id;
    MeshSpec mesh;
    Rgba color{0.8f, 0.8f, 0.8f, 1};
    double roughness = 0.6, metallic = 0;
    Vec3 at{};
    Rotation rotation{};
    Vec3 scale{1, 1, 1};
};
struct WorldSpec {
    Vec3 camera{0, 1.6, 4}, look{0, 0, 0};
    double field_of_view = 0.7853981633974483;  // vertical, radians (the document says degrees)
    Vec3 light{-0.4, -1, -0.3};                 // the sun's direction
    std::vector<NodeSpec> nodes;
};
struct Document {
    int version = 1;
    double width = 480, height = 320;  // the stage, in pixels
    Rgba background{0.06f, 0.07f, 0.1f, 1};
    std::optional<WorldSpec> world;
    std::filesystem::path directory;   // where files it names are (a glTF), set by whoever read it from a file
    std::vector<ObjectSpec> objects;
    StepSpec program;
};

// The document in `text`, checked whole: every problem, each where it is.
[[nodiscard]] std::expected<Document, Problems> read(std::string_view text);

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
                                                                 std::span<const std::string> values);

// One moment of an object, as drawn: where its origin is, its scale,
// rotation and fill, and the box its geometry covers on the stage.
struct ObjectState {
    std::string id;
    bool drawn = false;
    Vec2 position{}, scale{1, 1};
    double rotation = 0;
    double opacity = 1;  // its group opacity (a recipe's fade), apart from its fill's alpha
    std::optional<Rgba> fill;
    Vec2 low{}, high{};  // the bounds (empty when not drawn)
};
// A step of the document that governs a moment (Studio::at): its JSON
// pointer, when it runs, and the objects it moves — what to change to change
// what is seen then.
struct Governing {
    std::string where;                 // the step's JSON pointer
    double start = 0, end = 0;         // seconds
    double progress = 0;               // how far through it the moment is (0…1)
    std::vector<std::string> objects;  // the objects its own leaves move
};
// An operation the studio performed through hanim.control, and the decision.
struct Operation {
    std::string name;
    openas::Decision decision = openas::Decision::refuse;
};

// A document opened: its objects in an Engine of its own, its program
// prepared and played (paused) through hanim.control, ready to be sampled at
// any moment, in any order, the same each time.
class Studio {
public:
    [[nodiscard]] static std::expected<Studio, Problems> open(const Document& document);
    Studio(Studio&&) noexcept;
    Studio& operator=(Studio&&) noexcept;
    ~Studio();

    [[nodiscard]] const Document& document() const noexcept;
    // The program's length (infinite for a loop without a count).
    [[nodiscard]] seconds duration() const noexcept;
    [[nodiscard]] const PreparedProgram& plan() const noexcept;
    [[nodiscard]] std::span<const ProgramMarker> markers() const noexcept;
    // The operations performed so far (prepare, play, pause, seek …), in order.
    [[nodiscard]] std::span<const Operation> operations() const noexcept;

    // The steps that govern `time`, innermost first — those that move `object`
    // at that moment when one is named (empty: any): from a moment someone
    // points at to the step, and the pointer to its numbers, to change.
    [[nodiscard]] std::vector<Governing> at(seconds time, std::string_view object = {}) const;
    // Every object at `time` (clamped to the program), in the document's order.
    [[nodiscard]] std::expected<std::vector<ObjectState>, Problems> state(seconds time);
    // The stage at `time` as the display list `render` draws (the studio's own,
    // valid until the next call): for other renderers, or SVG.
    [[nodiscard]] std::expected<const mrender::DisplayList*, Problems> display(seconds time);
    // The stage at `time` drawn into `surface` (of the document's size).
    [[nodiscard]] std::expected<void, Problems> render(seconds time, mrender::raster::Surface& surface);
    // How a moment is drawn: pixels a unit of the stage, and whether each pixel keeps which object drew it.
    struct Drawing {
        float scale = 1;
        bool objects = false;
    };
    // The stage at `time` drawn into `surface` (the document's size times the scale), as `drawing` says.
    [[nodiscard]] std::expected<void, Problems> render(seconds time, mrender::raster::Surface& surface, const Drawing& drawing);
    // After a render that kept them: the object (its index in the document) that drew the pixel, if one did.
    [[nodiscard]] std::optional<std::size_t> object_at(int x, int y, int width) const;
    // After a render that kept them: the world's node that drew the pixel, and the channels that placed and coloured
    // it at that moment (node.translation, node.rotation, material.base …).
    struct WorldHit {
        std::string node;
        std::vector<std::string> channels;
    };
    [[nodiscard]] std::optional<WorldHit> world_at(int x, int y) const;
    // The camera's pose at `time` (the world's camera, then its camera steps).
    [[nodiscard]] CameraPose camera(seconds time) const;
    // The world's nodes at `time`: each one's place in the world (a glTF file's instances apart), in the document's order.
    struct NodePlace {
        std::string node;
        Placement world{};
    };
    [[nodiscard]] std::expected<std::vector<NodePlace>, Problems> world_nodes(seconds time);
    // The world at `time` drawn on a device: the mesh pass's GPU path (mrender.mesh.gpu, the contract the CPU
    // reference that `render` uses draws by) into `colour` (rgba8_unorm, a colour target that can be sampled) and
    // `depth` (d32_float, a depth target), both `width` × `height`, cleared to the document's background — what a
    // window shows under the plane's objects (`display`), nothing read back. The pass is made on the device at the
    // first call, its meshes and pictures loaded, and kept. Error: the document has no world, or the device refused.
    [[nodiscard]] std::expected<void, Problems> draw_world(seconds time, mlibs::rhi::Device& device, mlibs::rhi::Texture colour, mlibs::rhi::Texture depth,
                                                           std::uint32_t width, std::uint32_t height);

private:
    struct Data;
    explicit Studio(std::unique_ptr<Data> data) noexcept;
    std::unique_ptr<Data> data_;
};

// The studio's operations as an agent's subject, `document` (its catalog: studio.ops.xdef.ts): each reads a
// document from a file and answers as JSON — the plan, what governs a moment, objects' states, variants side by
// side, frames written — or changes it at a JSON pointer (`document.set`, `insert`, `remove`, `move`: the text
// spliced, the rest byte for byte, the whole document read before it is written). The `hanim` command is this
// subject behind the tool kernel's entries (meng.agent:host): `hanim document.check --file F`, `hanim mcp`; a test
// or a host session asks it the same way.
//
// Given a directory, it is also a designed subject (meng.agent.design@1): the directory's documents as a tree —
// `<doc>`, `<doc>/objects/<id>`, `<doc>/program/<i>/<j>…` —, each node's properties typed and written by the
// operations above, each document's time (its steps' spans), its picture at a moment and the object that drew a
// pixel. A `file` is then one of the directory's documents, named as there.
class Documents final : public meng::agent::DesignSubject {
public:
    Documents();
    explicit Documents(std::filesystem::path directory);
    ~Documents() override;
    Documents(const Documents&) = delete;
    Documents& operator=(const Documents&) = delete;

    [[nodiscard]] std::string_view name() const noexcept override { return "document"; }
    [[nodiscard]] std::string_view interface_name() const noexcept override { return "hanim.studio@1"; }
    [[nodiscard]] meng::agent::Capabilities capabilities() const noexcept override { return {.observation = true, .control = true}; }
    [[nodiscard]] std::span<const meng::agent::control::CatalogEntry> operations() const noexcept override { return catalog; }
    [[nodiscard]] meng::agent::control::Guide guide() const noexcept override;
    [[nodiscard]] std::string_view listing() const noexcept override { return studio::listing; }
    [[nodiscard]] std::uint64_t state_hash() const override;
    void operate(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer) override;

    // Designed only when given a directory.
    [[nodiscard]] meng::agent::Design* design() noexcept override;
    [[nodiscard]] meng::agent::Facets facets() const noexcept override;
    [[nodiscard]] meng::agent::Sources* sources() noexcept override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    // A moment of a document (`of`) as the vectors it is drawn from, for a window that draws them on its own device
    // (Meng Studio's preview): its display list at the document's own size — valid until the next call —, its size and
    // the colour behind it. The same list `preview` rasterises on the CPU.
    struct Drawn {
        const mrender::DisplayList* list = nullptr;  // the plane's objects (over the world, where there is one)
        float width = 0, height = 0;
        mrender::Color background;
        // A document with a world: its 3D stage drawn on a device under the plane (Studio::draw_world, at the same
        // moment) into a colour and a depth target of the size given. None: no world.
        std::function<std::expected<void, std::string>(mlibs::rhi::Device& device, mlibs::rhi::Texture colour, mlibs::rhi::Texture depth, std::uint32_t width,
                                                       std::uint32_t height)>
            world;
    };
    [[nodiscard]] std::expected<Drawn, std::string> drawn(std::string_view of, double time);
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    // The place a document.* request writes: its `node` and `property` (a file and a pointer: none).
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    // Its documents written off the caller's thread (a window's: an edit's frame does not wait for the disk), each
    // read as its latest edit left it; off: written at once (the command line, tests). Kept until it goes, then every
    // write waited for. A directory's alone.
    void write_behind(bool on);
    // Until every edit is on disk.
    void flush();

    struct Held;

private:
    // Where a request's `file` is: given a directory, one of its documents by name; otherwise as written.
    [[nodiscard]] std::expected<std::filesystem::path, std::string> file_of(std::string_view file) const;
    // `document.set`, `insert`, `remove`, `move`.
    void change(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer);
    // A document file's text as its latest edit left it (written yet or not). Error: why it does not read.
    [[nodiscard]] std::expected<std::string, std::string> read_file(const std::filesystem::path& file) const;
    std::unique_ptr<Held> held_;
};

}  // namespace hanim::studio
