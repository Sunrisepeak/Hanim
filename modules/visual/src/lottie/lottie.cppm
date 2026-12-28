// hanim.lottie — a Lottie animation as hanim's (D-359; the plan 2026-12-21's HX1): mlibs.lottie's model mapped once
// to hanim's values — every animated property a track of keys on hanim's eases (Lottie's handles are cubic-bézier
// eases; a hold is a hold), a position's spatial tangents a path its keys travel along by arc length, every path,
// trim and repeat hanim.core's own (`trim_contours`, `repeat`) — and the scene drawn at any time into mrender's
// display list: layers with their parents, in and out points, start times and stretches, precompositions (time
// remapped too), masks and track mattes (MR5's), shapes with their groups' transforms, fills and strokes (dashes
// too), linear and centred radial gradients. Drawing is a pure function of the time: any frame, in any order, the
// same list. What it cannot draw is not dropped in silence: each item is a refusal at its JSON pointer with what to
// write instead, left out or drawn without what it names.
//
//     auto model = mlibs::lottie::read(text, "loader.json");
//     auto scene = hanim::lottie::import(*model);
//     for (const auto& refusal : scene.refused) log(refusal.text());   // /layers/2/ef/0: an effect … (drawn without it)
//     scene.draw(hanim::seconds(0.5), list);                            // the frame at half a second
export module hanim.lottie;

import std;
export import hanim.core;
export import mlibs.lottie;
export import mrender.vector;
export import mlibs.geom;
export import hanim.object;

export namespace hanim::lottie {

// What the mapping did not take: where it is (its JSON pointer), what it is and what to write instead; `left_out`:
// whether it is not drawn at all, or what holds it is drawn without it.
struct Refusal {
    std::string at;
    std::string what;
    std::string instead;
    bool        left_out = true;
    [[nodiscard]] std::string text() const;  // at: what, left out (instead)
};

namespace detail {
struct SceneData;
}

// A text layer's glyphs as the caller sets them (its fonts, its shaping): a document's text in its font and size,
// justified as it says, each glyph's outline in the layer's units with the first line's baseline at y 0, in reading
// order. hanim.studio sets text with mlibs.text.
using SetText = std::function<std::expected<std::vector<mlibs::geom::PathData>, std::string>(const mlibs::lottie::Animation& animation,
                                                                                             const mlibs::lottie::TextDocument& document)>;

struct Options {
    SetText set_text;  // none: a text layer is refused, and says how to give it
};

// The animation as hanim draws it: its size, its time and the scene behind them.
class Scene {
public:
    int    width = 0, height = 0;   // the composition's, what it is drawn in
    double frame_rate = 60;
    double in_point = 0, out_point = 0;  // frames
    std::vector<Refusal> refused;

    // How long it plays: (out − in) frames at its rate.
    [[nodiscard]] seconds duration() const noexcept { return seconds{(out_point - in_point) / frame_rate}; }
    // The composition at `time` from its start (frame in_point + time × rate), recorded into `list` in the
    // composition's units. Before the start or after the end: the frame there, as the layers' times say.
    void draw(seconds time, mrender::DisplayList& list) const;
    // The same at a frame of the composition.
    void draw_frame(double frame, mrender::DisplayList& list) const;

private:
    friend Scene import(const mlibs::lottie::Animation& animation, const Options& options);
    std::shared_ptr<const detail::SceneData> data_;
};

// The animation mapped: what it draws, and every refusal.
[[nodiscard]] Scene import(const mlibs::lottie::Animation& animation, const Options& options = {});

// ── writing (HX2) ──────────────────────────────────────────────────────────

// A drawing at a moment, as baking takes it: its parts, each after its parent, with its place, paint and outline.
struct BakedPart {
    std::string id;
    std::optional<std::size_t> parent;  // an earlier part's index
    Transform2D local;
    double opacity = 1;                 // its group's opacity (a fade), apart from its fill's alpha
    std::optional<Rgba> fill;
    std::optional<PartStroke> stroke;
    mlibs::geom::FillRule fill_rule = mlibs::geom::FillRule::nonzero;
    std::vector<PathContour> contours;
    bool drawn = true;                  // false: not on the stage at that moment
};
using Sampler = std::function<std::expected<std::vector<BakedPart>, std::string>(seconds time)>;

struct BakeOptions {
    int width = 512, height = 512;
    double frame_rate = 60;
    seconds duration{1};
    std::string name;
    std::optional<Rgba> background;  // a solid layer under everything (Lottie has no background of its own)
};
// What baking made: the animation, and what it costs — its keyframes (a value written where it changes, with the
// frames either side of a change, so the course between frames is a line) and its size written compact.
struct Baked {
    mlibs::lottie::Animation animation;
    std::size_t keyframes = 0;
    std::size_t bytes = 0;
};

// A drawing over time as a Lottie animation, sampled at every frame: a shape layer a part (parented as the parts
// are), its transform, opacity, outline, fill and stroke keyed where they change. What Lottie interpolates between
// two frames is a line, so the animation agrees with the drawing at every frame and is near it between. Refused
// (said): parts whose outline changes its number of points between frames are held, not moved, between them.
[[nodiscard]] std::expected<Baked, std::string> bake(const Sampler& sample, const BakeOptions& options);

}  // namespace hanim::lottie
