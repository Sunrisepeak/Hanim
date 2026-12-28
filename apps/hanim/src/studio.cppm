// hanim.studio — animation as a document an Agent (or a person) writes (hanim.document: its model, reader and
// making), and the tool that checks, samples and renders it without a GUI (convergence plan M4: the animation
// tool's CLI).
//
// The studio gives a document its extensions (`extensions`: formulas set in Latin Modern Math, graphs and surfaces
// of hanim.math) and, in `Studio::open`, its 3D world. `Studio` operates it through hanim.control (each call
// admitted by meng.agent.control, recorded) and draws any moment with the shared renderer (hanim.render.vector into
// mrender's CPU raster, the world by the mesh pass); `state` says where every object is and what it covers, so a
// check needs no pixels.
//
//     auto document = hanim::document::read(text, hanim::studio::extensions());   // or every problem
//     auto studio = hanim::studio::Studio::open(*document);
//     studio->render(seconds(0.5), surface);              // pixels at 0.5 s
//     studio->state(seconds(0.5));                        // positions, bounds
export module hanim.studio;

import mlibs.geom;
import std;
export import hanim;
export import hanim.document;
export import hanim.control;
export import hanim.render.vector;
export import hanim.lottie;
export import mrender.raster;
export import meng.agent.control;
export import meng.agent;
export import :catalog;
export import :sources;
import meng.agent.documents;
import meng.agent.documents.code;
import mlibs.rhi;
import mlibs.ts;

// The document's names, in the studio's own code (not exported: an importer names them hanim::document's).
namespace hanim::studio {
using namespace hanim::document;
}

export namespace hanim::studio {

// What the studio gives a document beside its world (which `Studio::open` makes): formulas, set by mlibs.text's math
// in Latin Modern Math through HarfBuzz and matched for morphs by hanim.math; graphs and surfaces, read by hanim.math.
[[nodiscard]] const Extensions& extensions();

// One moment of an object, as drawn: where its origin is, its scale,
// rotation and fill, and the box its geometry covers on the stage.
struct ObjectState {
    std::string id;
    bool drawn = false;
    bool outline = false;  // on the stage and not drawn itself: a combination is made of it
    Vec2 position{}, scale{1, 1};
    double rotation = 0;
    double opacity = 1;  // its group opacity (a recipe's fade), apart from its fill's alpha
    std::optional<Rgba> fill;
    Vec2 low{}, high{};  // the bounds (empty when neither drawn nor part of a combination)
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
    // Every step that moves what another still moves is told, each with the other's pointer and when it ends.
    [[nodiscard]] static std::expected<Studio, Problems> open(const Document& document);
    // What is at an address, as `hanim::document::read` takes it: a document's JSON as it is, or an animation made in code
    // (`src/rise.ts`, `src/film.ts#fall`: what that module exports, `animation({…})` of "hanim") evaluated — no clock, no
    // random, no files but its project's modules. `directory`: where the files it names are found.
    struct Written {
        std::string text;
        std::filesystem::path directory;
    };
    [[nodiscard]] static std::expected<Written, std::string> written(std::string_view address);
    // A document's text read and opened, the files it names (a glTF) found in `directory`.
    [[nodiscard]] static std::expected<Studio, Problems> open(std::string_view text, const std::filesystem::path& directory);
    Studio(Studio&&) noexcept;
    Studio& operator=(Studio&&) noexcept;
    ~Studio();

    [[nodiscard]] const Document& document() const noexcept;
    // Whether a frame is developed from light (a look, a cloud in the world): a picture `render` makes, which no display
    // list says whole.
    [[nodiscard]] bool developed() const noexcept;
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
    // The parts the stage draws at a moment, as hanim.lottie bakes them: each object's parts (`<object>/<part>`),
    // parented as they are, with their places, paint, outlines and the object's fade (on every part of it).
    [[nodiscard]] std::expected<std::vector<lottie::BakedPart>, Problems> baked(seconds time);
    // The stage at `time` as the display list `render` draws (the studio's own,
    // valid until the next call): for other renderers, or SVG.
    [[nodiscard]] std::expected<const mrender::DisplayList*, Problems> display(seconds time);
    // The stage at `time` drawn into `surface` (of the document's size).
    [[nodiscard]] std::expected<void, Problems> render(seconds time, mrender::raster::Surface& surface);
    // How a moment is drawn: pixels a unit of the stage, and whether each pixel keeps which object drew it.
    struct Drawing {
        float scale = 1;
        bool objects = false;
        // Only which object drew each pixel is wanted (with `objects`): a world is drawn with nothing of its light worked
        // out that no pixel's owner depends on; its colours are nobody's.
        bool unlit = false;
        // A picture made while something is being changed: one look at the moment, at the middle of what the shutter
        // sees, in place of its many — no motion blur. Colours, light and places are the whole picture's.
        bool sharp = false;
        // What a developed picture (`developed`) is drawn on; none: the CPU, the same bytes on every machine. The studio keeps
        // what it made there: the device outlives it.
        mlibs::rhi::Device* device = nullptr;
        // Asked to stop, a developed picture is given up between two instants of its shutter: an error.
        std::stop_token let_go = {};
    };
    // The stage at `time` drawn into `surface` (the document's size times the scale), as `drawing` says.
    [[nodiscard]] std::expected<void, Problems> render(seconds time, mrender::raster::Surface& surface, const Drawing& drawing);
    // What a window shows of the document at `time`, drawn on its device onto a texture of `width` × `height` (rgba8, a colour
    // target), nothing read back: of one seen through its look, all of it, `sharp` as `Drawing`'s; of any other its world,
    // which its plane's list goes over (`display`). The same film as `render`'s.
    [[nodiscard]] std::expected<void, Problems> draw(seconds time, mlibs::rhi::Device& device, mlibs::rhi::Texture onto, std::uint32_t width, std::uint32_t height, bool sharp = false);
    // The device it drew on goes: what it made there is destroyed now, and made again on the next.
    void device_leaves();
    // After a render that kept them: the object (its index in the document) that drew the pixel, if one did.
    [[nodiscard]] std::optional<std::size_t> object_at(int x, int y, int width) const;
    // After a render that kept them: the world's node that drew the pixel, and the channels that placed and coloured
    // it at that moment (node.translation, node.rotation, material.base …).
    struct WorldHit {
        std::string node;
        std::vector<std::string> channels;
    };
    [[nodiscard]] std::optional<WorldHit> world_at(int x, int y) const;
    // Where each of them is drawn at `time` in a picture of `width` × `height`: the outermost pixels of every object (none:
    // nothing of it drawn), and of every node of the world that draws one, a cloud's points among them. The last answer is
    // kept: a document that stays as it is is asked once for a moment.
    struct Extent {
        int left = 0, top = 0, right = 0, bottom = 0;  // each inside
    };
    struct Drawn {
        std::vector<std::optional<Extent>>                        objects;
        std::map<std::string, std::optional<Extent>, std::less<>> nodes;
    };
    [[nodiscard]] std::expected<Drawn, Problems> drawn(seconds time, int width, int height);
    // The world's clouds at `time` as the camera sees them in a picture of `width` × `height`: each one's node and the
    // box of the points it draws there (one that draws none is left out).
    struct CloudBox {
        std::string node;
        float left = 0, top = 0, right = 0, bottom = 0;
    };
    [[nodiscard]] std::expected<std::vector<CloudBox>, Problems> cloud_boxes(seconds time, int width, int height);
    // The camera's pose at `time` (the world's camera, then its camera steps).
    [[nodiscard]] CameraPose camera(seconds time) const;
    // The world's nodes at `time`: each one's place in the world (a glTF file's instances apart), in the document's order.
    struct NodePlace {
        std::string node;
        Placement world{};
    };
    [[nodiscard]] std::expected<std::vector<NodePlace>, Problems> world_nodes(seconds time);
    // The form of a node of the world as it is at `time` — a character's as it is posed —, in the node's own axes and
    // units, before its scale. Error: it has none of its own (a cloud of points, a node that is not there).
    [[nodiscard]] std::expected<mlibs::geom::ClusteredMesh, std::string> form_of(std::string_view node, seconds time);
    // The world's characters at `time`: each joint's place in the world and how it is turned beyond what plays, the
    // file's clips, and how far each look (radians) and reach (metres) ended from what was asked.
    struct CharacterState {
        struct Joint {
            std::string name, parent;  // parent empty: a root
            Placement world{};
            Rotation turned{};
        };
        struct Clip {
            std::string name;
            double duration = 0;
        };
        struct Held {
            std::string name;
            double off = 0;
        };
        std::string node;
        std::vector<Joint> joints;  // parents first
        std::vector<Clip> clips;
        std::vector<Held> looks, reaches;
        double speed = 0;                   // metres a second it goes at (0: it stands)
        std::vector<std::string> unfitted;  // joints of its other files' clips that its skeleton has not
    };
    [[nodiscard]] std::expected<std::vector<CharacterState>, Problems> characters(seconds time);

private:
    // A developed document's picture made on `drawing`'s device or the CPU, there to be copied or shown; `onto`: a texture
    // of the device to make it on.
    [[nodiscard]] std::expected<void, Problems> develop(seconds time, int width, int height, const Drawing& drawing, mlibs::rhi::Texture onto);
    struct Data;
    explicit Studio(std::unique_ptr<Data> data) noexcept;
    // How far, in the picture's pixels, what moves the most goes between two moments.
    [[nodiscard]] std::expected<double, Problems> farthest(seconds from, seconds to, int width, int height);
    // Opened, or why not; `meets` the step refused, when it is that it moves what another still does.
    [[nodiscard]] static std::expected<Studio, Problems> open_once(const Document& document, std::optional<std::string>& meets);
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
    // `modules`: what a project's code may import by name beside "hanim", carried by the program — outside a workspace
    // that offers them there is no other. `projects`: the program's projects, where another domain reads and writes the
    // same code (none: its own).
    explicit Documents(std::filesystem::path directory, std::vector<mlibs::ts::NamedModule> modules = {}, meng::agent::documents::code::Projects* projects = nullptr);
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
    // A node's place: in its document's file, or in the module that writes it.
    [[nodiscard]] std::expected<meng::agent::SourcePlace, std::string> source_of(std::string_view address) override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignNode>, std::string> children(std::string_view address) override;
    [[nodiscard]] std::vector<meng::agent::NodeKind> kinds() const override;
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> properties(std::string_view address) override;
    [[nodiscard]] std::expected<meng::agent::DesignTime, std::string> time(std::string_view at) override;
    [[nodiscard]] std::vector<std::string> formats() const override;
    [[nodiscard]] std::expected<meng::agent::Picture, std::string> preview(const meng::agent::PreviewAsk& ask) override;
    [[nodiscard]] std::optional<Extent> extent(std::string_view of) override;
    // A moment of a document (`of`) as the vectors it is drawn from, for a window that draws them on its own device
    // (Meng Studio's preview): its display list at the document's own size — valid until the next call —, its size and
    // the colour behind it. The same list `preview` rasterises on the CPU.
    struct Drawn {
        const mrender::DisplayList* list = nullptr;  // the plane's objects (over the world, where there is one); none: they are in it
        float width = 0, height = 0;
        mrender::Color background;
        bool sharp = false;  // without a shutter's blur, while the document is changed or its moment moves: the whole is owed
        // Its world, or all of one seen through its look, drawn on a device onto a target of the size given (`Studio::draw`).
        // None: the list is all there is.
        std::function<std::expected<void, std::string>(mlibs::rhi::Device& device, mlibs::rhi::Texture onto, std::uint32_t width, std::uint32_t height)> world;
    };
    [[nodiscard]] std::expected<Drawn, std::string> drawn(std::string_view of, double time);
    // The device worlds were drawn on goes (`Studio::device_leaves`), of every document opened.
    void device_leaves();
    [[nodiscard]] std::expected<std::vector<std::string>, std::string> at(std::string_view of, double x, double y, double time) override;
    // Each object the document draws at the moment: the box of the pixels it drew, moved by its `at`.
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignBox>, std::string> boxes(std::string_view of, double time) override;
    // A document's world at a moment: each node's place, turn and size (its mesh's size times its scale), as a 3D editor
    // draws and moves it — `at`, `rotation` and `scale` written.
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignPlacement>, std::string> placements(std::string_view of, double time) override;
    [[nodiscard]] std::expected<meng::agent::DesignForm, std::string> form(std::string_view at, double time) override;
    // The place a document.* request writes: its `node` and `property` (a file and a pointer: none).
    [[nodiscard]] std::optional<Place> place_of(const meng::agent::Request& request) const override;
    // `assets`: the files its documents name beside them (a world node's glTF), each by its name, its content's hash
    // and the nodes that name it.
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignAsset>, std::string> assets() override;
    // `diff`: the documents as other texts make them (by file name; one not given as it is now), read only.
    [[nodiscard]] std::expected<std::unique_ptr<meng::agent::Design>, std::string> version(const std::map<std::string, std::string>& texts) override;
    // Its documents written off the caller's thread (a window's: an edit's frame does not wait for the disk), each
    // read as its latest edit left it; off: written at once (the command line, tests). Kept until it goes, then every
    // write waited for. A directory's alone.
    void write_behind(bool on);
    // The clock a change's age is read on, in seconds (none: the steady clock): a picture asked within 0.3 s of a
    // change is the sharp one (Studio::Drawing).
    void clock(std::function<double()> now);
    // What the pictures `preview` gives of documents seen through their look are drawn on, asked for when the first one is
    // (it gives none: the CPU); it outlives the documents.
    void draw_on(std::function<mlibs::rhi::Device*()> device);
    // What `document.render` draws such a document on, by the word its `device` gives; none: `draw_on`'s, or the CPU.
    void render_on(mlibs::rhi::Drawers drawers);
    // How many edited files are not on disk yet, and why a write failed.
    [[nodiscard]] meng::agent::documents::Writes::Waiting waiting() const;
    // Until every edit is on disk.
    void flush();

    struct Held;

private:
    // A node's properties as its document writes them.
    [[nodiscard]] std::expected<std::vector<meng::agent::DesignProperty>, std::string> written_properties(std::string_view address);
    // Where a request's `file` is: given a directory, one of its documents by name; otherwise as written.
    [[nodiscard]] std::expected<std::filesystem::path, std::string> file_of(std::string_view file) const;
    // What draws what `asked` names: "auto", "gpu" or "cpu" (render_on's, else draw_on's).
    [[nodiscard]] std::expected<mlibs::rhi::Drawer, std::string> drawer(std::string_view asked) const;
    // The directory designed (empty: none, a request's files are paths as written).
    [[nodiscard]] const std::filesystem::path& directory() const noexcept;
    // `document.set`, `insert`, `remove`, `move`.
    // `document.character`: a character at a moment; `document.key`: a joint of it keyed there, one change.
    void character(const meng::agent::Request& request, meng::agent::Answer& answer);
    void key(const meng::agent::Request& request, meng::agent::Answer& answer);
    void change(std::string_view operation, const meng::agent::Request& request, meng::agent::Answer& answer);
    // A document file's text as its latest edit left it (written yet or not). Error: why it does not read.
    [[nodiscard]] std::expected<std::string, std::string> read_file(const std::filesystem::path& file) const;
    std::unique_ptr<Held> held_;
};

// A document's frames drawn several at once — each is a function of its time alone — and given in order: as many stages of
// the document as there are cores, each taking the next frame that is left; on a device, as many as keep it busy.
class Frames {
public:
    struct Asked {
        std::vector<double>       times;             // a frame each, seconds
        float                     scale = 1;         // pixels a unit of the document
        mlibs::rhi::SharedDevice* device = nullptr;  // `Studio::Drawing::device`, the stages' together; it outlives this
        // Done with a frame where it was drawn, on that thread: its picture written, its objects read.
        std::function<std::expected<void, Problems>(Studio& stage, std::size_t index, const mrender::raster::Surface& picture)> then = {};
    };
    // `stage`: the document opened; the others are opened as they begin.
    Frames(Studio stage, Asked asked);
    ~Frames();
    Frames(const Frames&) = delete;
    Frames& operator=(const Frames&) = delete;

    // The first frame asked for will be `index`, soon: it and those after it are drawn from now on.
    void begin(std::size_t index);
    // Frame `index`: any one first, then the one after the last asked for. Waited for, while some after it are drawn; good
    // until the next is asked for.
    [[nodiscard]] std::expected<const mrender::raster::Surface*, Problems> frame(std::size_t index);
    // Every frame that is left drawn, and done with.
    [[nodiscard]] std::expected<void, Problems> all();
    // The stage given, when nothing is being drawn on it: after the last frame.
    [[nodiscard]] Studio& stage() noexcept;

private:
    struct Data;
    std::unique_ptr<Data> data_;
};

}  // namespace hanim::studio
