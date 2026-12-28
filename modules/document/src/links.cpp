// What is found from other things, the extension `links()`: the words of a combination, a line, a trace and a taken `at`
// read and checked, what each segment of a stage shows, and where things stand — all found from the others at the moment
// asked for, so that a moment sought is the moment played. A combination's outline is kept until one of its parts changes;
// a trace's way is kept as it is found; morphs with such an outline at an end are prepared once.
//
// The engine animates a stand-in (its place, paint, opacity and drawing on are the track's, as any object's). Where a
// frame is asked for, what the relations say is put in its place (the outline by FrameView::reshaped), so that what draws,
// samples and exports a frame takes one path. A morph from such an outline begins with the one it has as the step begins;
// into one it arrives at the one it has as the step ends, and keeps it.
module hanim.document;

import std;
import mlibs.names;
import mlibs.geom;
import nlohmann.json;

namespace hanim::document {

namespace {

namespace geom = mlibs::geom;
constexpr std::size_t none = std::numeric_limits<std::size_t>::max();
constexpr double step_of_a_way = 1.0 / 30;  // a trace's way is found a thirtieth of a second at a time …
constexpr double way_tolerance = 0.02;      // … its curves within this of it (units: a tenth of a pixel up to five times near)
constexpr double world_tolerance = 5e-4;    // … a node's in the world's units (a seventh of a pixel three units off, at 40°)
constexpr int finest = 6;                   // … halved this many times at most where it turns sharply or breaks off

// An outline in an object's own space, as a frame holds one: of its one part.
struct Outline {
    std::vector<MorphContourInfo> contours;
    std::vector<ShapeCubic> cubics;
    void clear() { contours.clear(), cubics.clear(); }
    void assign(std::span<const MorphContourInfo> of, std::span<const ShapeCubic> with) {
        contours.assign(of.begin(), of.end()), cubics.assign(with.begin(), with.end());
    }
};

Vec2 mixed(Vec2 from, Vec2 to, double part) noexcept { return {from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part}; }

// A contour drawn call by call (mlibs.geom's ribbon) taken into an outline: every segment a cubic, a line's too.
struct Contoured {
    Outline&    outline;
    Vec2        start{};
    std::size_t begun = 0;
    void move_to(Vec2 to) { start = to, begun = outline.cubics.size(); }
    void line_to(Vec2 to) {
        const Vec2 from = reached();
        outline.cubics.push_back({from, mixed(from, to, 1.0 / 3), mixed(from, to, 2.0 / 3), to});
    }
    void cubic_to(Vec2 first, Vec2 second, Vec2 to) { outline.cubics.push_back({reached(), first, second, to}); }
    void close() { outline.contours.push_back({0, outline.contours.size(), begun, outline.cubics.size() - begun, true}); }
    [[nodiscard]] Vec2 reached() const { return outline.cubics.size() == begun ? start : outline.cubics.back().end; }
};

// A region's edges as cubics: lines, and the curves it was made of (no arcs: what is combined here has none).
void cubics_of(const geom::Region& region, Outline& out) {
    out.clear();
    const auto at = [](geom::Vec2d place) { return Vec2{place.x, place.y}; };
    for (const geom::Contour& contour : region.contours) {
        out.contours.push_back({0, out.contours.size(), out.cubics.size(), contour.edges.size(), true});
        Vec2 from = at(contour.from);
        for (const geom::Edge& edge : contour.edges) {
            const Vec2 to = at(edge.to);
            if (edge.kind == geom::Edge::Kind::cubic) out.cubics.push_back({from, at(edge.first), at(edge.second), to});
            else out.cubics.push_back({from, mixed(from, to, 1.0 / 3), mixed(from, to, 2.0 / 3), to});
            from = to;
        }
    }
}

// A cubic of the plane or of the world, and the little arithmetic a way is found with.
template <class V>
struct Curve {
    V start{}, control1{}, control2{}, end{};
};
Vec2 add(Vec2 a, Vec2 b) noexcept { return {a.x + b.x, a.y + b.y}; }
Vec3 add(Vec3 a, Vec3 b) noexcept { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec2 sub(Vec2 a, Vec2 b) noexcept { return {a.x - b.x, a.y - b.y}; }
Vec3 sub(Vec3 a, Vec3 b) noexcept { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec2 times(Vec2 a, double by) noexcept { return {a.x * by, a.y * by}; }
Vec3 times(Vec3 a, double by) noexcept { return {a.x * by, a.y * by, a.z * by}; }
double squared(Vec2 a) noexcept { return a.x * a.x + a.y * a.y; }
double squared(Vec3 a) noexcept { return a.x * a.x + a.y * a.y + a.z * a.z; }
template <class V>
V on(const Curve<V>& curve, double u) noexcept {
    const double v = 1 - u;
    return add(add(times(curve.start, v * v * v), times(curve.control1, 3 * v * v * u)), add(times(curve.control2, 3 * v * u * u), times(curve.end, u * u * u)));
}
// The way of `at` from one moment to another as curves: the place and the speed at each end, halved until the curve is
// within `tolerance` of the way itself; where it has no place (not on the stage, out of sight), there is a gap.
template <class V, class At>
void fitted(const At& at, double a, std::optional<V> first, double b, std::optional<V> last, int depth, double tolerance, std::vector<Curve<V>>& out) {
    const double middle = (a + b) / 2;
    const auto halve = [&](std::optional<V> half) {
        fitted(at, a, first, middle, half, depth + 1, tolerance, out);
        fitted(at, middle, half, b, last, depth + 1, tolerance, out);
    };
    if (!first || !last) {
        if (depth < finest && (first || last || depth < 2)) halve(at(middle));
        return;
    }
    const double small = (b - a) / 64;
    const std::optional<V> after = at(a + small), before = at(b - small);
    const V p = *first, q = *last, third = times(sub(q, p), 1.0 / 3);
    const V leaving = after ? times(sub(*after, p), 64.0 / 3) : third, coming = before ? times(sub(q, *before), 64.0 / 3) : third;
    const Curve<V> curve{p, add(p, leaving), sub(q, coming), q};
    bool close = true;
    for (const double u : {0.25, 0.5, 0.75}) {
        const std::optional<V> there = at(a + (b - a) * u);
        close = there && squared(sub(on(curve, u), *there)) <= tolerance * tolerance;
        if (!close) break;
    }
    if (close) {
        if (!(curve.control1 == p && curve.control2 == p && q == p)) out.push_back(curve);  // standing still draws nothing
    } else if (depth < finest) {
        halve(at(middle));
    } else if (!(p == q)) {
        out.push_back({p, add(p, third), sub(q, third), q});
    }
}

struct Morphing;
// What an object shows in a segment of its track.
struct Source {
    enum class Is : std::uint8_t {
        own,   // the engine's: its own outline, or the shape a morph made it
        live,  // what its relations make it at the moment: a combination, a line, a trace
        kept,  // the outline a morph into one of those left it with
    };
    Is is = Is::own;
    std::size_t object = none;         // live: which
    std::shared_ptr<Morphing> from;    // kept: the morph that left it
};
// A morph with a found outline at an end: prepared once (when first asked for), sampled as the track's frames are.
struct Morphing {
    std::size_t segment = 0, object = 0, target = none;  // target: the one morphed into whose outline is found (none: a shape)
    double start = 0;                                    // of the program's course
    Source before;
    bool ready = false;
    PreparedObjectAnimation plan;
    std::vector<FramePart> parts;
    std::vector<ShapeCubic> cubics;
    std::vector<double> values;
    Outline outline;  // as last sampled
    Outline leaves;   // the found outline it arrives at, which the object keeps
};
struct Segment {
    Source source;
    std::shared_ptr<Morphing> morph;  // set: the source is what the morph goes from, before it begins
    [[nodiscard]] bool own() const noexcept { return !morph && source.is == Source::Is::own; }
};

struct Combination {
    geom::Combine how = geom::Combine::unite;
    std::string id;
    Vec2 origin{};
    std::vector<std::vector<std::size_t>> of;  // for each name of `of`, its objects
    // The operands' outlines in this object's space, an object each, as now and as what is kept was found from them; what
    // each fills, and each name's objects together.
    std::vector<geom::Region> now, kept, filled, together;
    bool found = false;
    Outline outline;
    std::uint64_t asked = 0;  // the asking (Held::asked) and …
    double time = 0;          // … the moment `outline` was last seen to be what its parts make
};

// Where something named is: an object or a node of the world, or a place.
struct Ref {
    std::size_t object = none;
    std::string node;
    Vec2 at{};
};
// Where an object stands at a moment, in its own space (the plane's, or the stage's when pinned).
struct Place {
    Vec2 at{};
    double scale = 1;
    bool seen = true;  // not: what it is taken from is behind the camera
};
struct Taking {
    Taken taken;
    std::array<Ref, 2> of;
};
struct Lining {
    std::array<Ref, 2> ends;
    Outline outline;
};
struct Tracing {
    std::size_t of = none;  // an object, or else …
    std::string node;       // … a node of the world, whose way is kept in the world and seen as the camera is
    double from = 0;
    std::optional<double> until;
    double width = 0;       // a node's ribbon where it is as far as the camera first looks
    std::vector<Curve<Vec2>> way;    // the whole steps found, joined where one ends as the next begins
    std::vector<Curve<Vec3>> world;  // … a node's
    std::vector<std::size_t> reached;  // … and how many curves after each
    std::vector<Curve<Vec2>> last;     // the part of a step up to the end
    std::vector<Curve<Vec3>> last_world;
    double drawn = std::numeric_limits<double>::quiet_NaN();  // the end the outline was last made to (an object's)
    std::vector<Vec2> along;  // a ribbon's middle and its half widths
    std::vector<double> half;
    Outline outline;
};

struct Held {
    PreparedProgram plan;
    Sights sights;
    ObjectRegistry registry;                               // the outlines morphed into, captured
    std::vector<Segment> segments;                         // by the plan's segment
    std::vector<std::optional<Combination>> combinations;  // by object
    std::vector<std::optional<Lining>> lines;              // by object
    std::vector<std::optional<Tracing>> traces;            // by object
    std::vector<std::optional<Taking>> takings;            // by object
    std::vector<char> pinned;                              // by object
    struct Shown {
        std::vector<FramePart> parts;
        Outline squashed;
        std::vector<std::array<double, 6>> world;
    };
    std::vector<Shown> shown;  // by object: a frame whose outline was replaced borrows these
    struct Stood {
        std::uint64_t asked = 0;
        double time = 0;
        Place place;
    };
    // What is named by several is found once an asking and moment: a chain of relations costs its length, not two to
    // it. An asking is one frame asked of the stage; the host's camera and playback are as they were all through it.
    std::uint64_t asked = 0;
    std::vector<Stood> stood;  // by object: where one that takes its place from others was last found to be
    std::size_t combined = 0;
};

// An outline kept as an object a morph goes into: `of`'s part with `outline` for its contours.
std::expected<Snapshot, std::string> captured(ObjectRegistry& registry, const Snapshot& of, const Outline& outline) {
    const CapturedPart& part = of.parts().front();
    PartDescription made{.id = std::string(part.id), .local = part.local, .contours = {}, .fill = part.fill, .stroke = part.stroke};
    std::vector<ShapeSegment> segments;
    for (const MorphContourInfo& contour : outline.contours) {
        const auto cubics = std::span(outline.cubics).subspan(contour.first_cubic, contour.cubic_count);
        segments.clear();
        for (const ShapeCubic& cubic : cubics) segments.push_back(ShapeSegment::cubic(cubic.control1, cubic.control2, cubic.end));
        auto copied = Contour::copy({cubics.front().start, segments, contour.closed}, segments.size());
        if (!copied) return std::unexpected(std::string(describe(copied.error()).text));
        made.contours.push_back(std::move(*copied));
    }
    const auto object = registry.create({{std::move(made)}});
    if (!object) return std::unexpected(std::string(describe(object.error()).text));
    auto snapshot = registry.capture(*object);
    if (!snapshot) return std::unexpected(std::string(describe(snapshot.error()).text));
    return std::move(*snapshot);
}

// Finds what the relations and the morphs of what they make show: the stage's playback read at the moments asked for.
class Finder {
public:
    Finder(Held& combining, Engine& engine, PlaybackRef playback, const Stage& stage, const Stage::Seek& seek, std::optional<double>& at)
        : combining_(combining), engine_(engine), playback_(playback), stage_(stage), seek_(seek), at_(at) {}

    // The object's frame at `time` of the program, its outline and place those its relations make them.
    std::expected<EngineFrame, std::string> frame(std::size_t object, double time) {
        const double moment = stage_.moment_of(object, time);
        auto frame = read(object, moment);
        if (!frame || frame->geometry.parts.empty()) return frame;
        const Segment& segment = combining_.segments[frame->segment_index];
        const bool taken = combining_.takings[object].has_value();
        if (segment.own() && !taken) return frame;
        const double progress = frame->geometry.progress;
        const Outline* outline = nullptr;
        if (segment.morph && natural(moment) >= segment.morph->start) {
            Morphing& morph = *segment.morph;
            if (auto ready = prepare(morph); !ready) return std::unexpected(ready.error());
            const auto sampled = morph.plan.sample(progress, {morph.parts, morph.cubics, morph.values});
            if (!sampled) return std::unexpected("its morph cannot be sampled: " + sampled.error().text());
            morph.outline.assign(sampled->contours, sampled->cubics);
            outline = &morph.outline;
        } else if (const Source& source = segment.morph ? segment.morph->before : segment.source; source.is != Source::Is::own) {
            auto found = of(source, time);
            if (!found) return std::unexpected(found.error());
            outline = *found;
        }
        std::optional<Place> place_of;
        if (taken) {
            auto found = place(object, time);
            if (!found) return std::unexpected(found.error());
            place_of = *found;
        }
        frame = read(object, moment);  // finding them moved the playback
        if (!frame) return frame;
        replace(object, *frame, outline, place_of);
        return frame;
    }

    // The outline a source other than the engine's is at `time`.
    std::expected<const Outline*, std::string> of(const Source& source, double time) {
        if (source.is == Source::Is::live) return related(source.object, time);
        if (auto ready = prepare(*source.from); !ready) return std::unexpected(ready.error());
        return &source.from->leaves;
    }
    // … what an object's relations make it at `time`.
    std::expected<const Outline*, std::string> related(std::size_t object, double time) {
        if (combining_.lines[object]) return lined(object, time);
        if (combining_.traces[object]) return traced(object, time);
        return combined(object, time);
    }

    // Where a point of one space is in another at `time`: the view moves what is not pinned.
    [[nodiscard]] Vec2 carried(Vec2 point, bool from_pinned, bool to_pinned, double time) const {
        if (from_pinned == to_pinned) return point;
        const geom::Affine view = stage_.view(stage_.turned_back(time));
        const geom::AffineD by{view.a, view.b, view.c, view.d, view.e, view.f};
        const auto through = to_pinned ? std::optional(by) : by.inverse();
        if (!through) return point;
        const auto [across, down] = through->apply(point.x, point.y);
        return {across, down};
    }
    // Where a node of the world is seen at `time`, told in a space; how much nearer than the camera first looked.
    std::expected<std::pair<Place, double>, std::string> seen(const std::string& node, double time, bool pinned) {
        const double moment = stage_.turned_back(time);
        const auto there = combining_.sights.place(node, moment);
        if (!there) return std::unexpected(there.error());
        const auto sight = combining_.sights.see(*there, moment);
        at_.reset();  // the host moved the playback to find them
        if (!sight) return std::unexpected(sight.error());
        const double near = sight->seen && sight->depth > 0 ? sight->first / sight->depth : 1.0;
        return std::pair{Place{carried(sight->at, true, pinned, time), 1.0, sight->seen}, near};
    }
    // Where something named is at `time`, told in a space.
    std::expected<Place, std::string> where(const Ref& ref, double time, bool pinned) {
        if (!ref.node.empty()) {
            auto node = seen(ref.node, time, pinned);
            if (!node) return std::unexpected(node.error());
            return node->first;
        }
        if (ref.object == none) return Place{ref.at, 1.0, true};
        auto there = place(ref.object, time);
        if (!there) return there;
        there->at = carried(there->at, combining_.pinned[ref.object], pinned, time);
        return there;
    }
    // Where an object stands at `time`: as its steps have it, and what it takes from others.
    std::expected<Place, std::string> place(std::size_t object, double time) {
        auto frame = read(object, stage_.moment_of(object, time));
        if (!frame) return std::unexpected(frame.error());
        if (frame->geometry.parts.empty()) return Place{};
        const Transform2D local = frame->geometry.parts.front().local;
        Place out{{local.tx, local.ty}, 1.0, true};
        if (!combining_.takings[object]) return out;
        Held::Stood& stood = combining_.stood[object];
        if (stood.asked == combining_.asked && stood.time == time) return stood.place;
        const auto kept = [&](const Place& place) {
            stood = {combining_.asked, time, place};
            return place;
        };
        const Taking& taking = *combining_.takings[object];
        const bool pinned = combining_.pinned[object];
        if (!taking.taken.node.empty()) {
            auto node = seen(taking.taken.node, time, pinned);
            if (!node) return std::unexpected(node.error());
            const auto [there, near] = *node;
            return kept({{there.at.x + taking.taken.plus.x, there.at.y + taking.taken.plus.y}, taking.taken.size > 0 ? dm::exp(taking.taken.size * dm::log(near)) : 1.0, there.seen});
        }
        for (std::size_t coordinate = 0; coordinate < 2; ++coordinate) {
            if (!taking.taken.takes(coordinate)) continue;
            auto there = where(taking.of[coordinate], time, pinned);
            if (!there) return there;
            const double value = taking.taken.axis[coordinate] == 0 ? there->at.x : there->at.y;
            (coordinate == 0 ? out.at.x : out.at.y) = value + (coordinate == 0 ? taking.taken.plus.x : taking.taken.plus.y);
            out.seen = out.seen && there->seen;
        }
        return kept(out);
    }

    // A stroke from one end to the other; nothing while an end is out of sight or both are one place.
    std::expected<const Outline*, std::string> lined(std::size_t object, double time) {
        Lining& line = *combining_.lines[object];
        std::array<Place, 2> ends;
        for (std::size_t end = 0; end < 2; ++end) {
            auto there = where(line.ends[end], time, combining_.pinned[object]);
            if (!there) return std::unexpected(there.error());
            ends[end] = *there;
        }
        line.outline.clear();
        const Vec2 from = ends[0].at, to = ends[1].at;
        if (ends[0].seen && ends[1].seen && from != to) {
            line.outline.cubics.push_back({from, mixed(from, to, 1.0 / 3), mixed(from, to, 2.0 / 3), to});
            line.outline.contours.push_back({0, 0, 0, 1, false});
        }
        return &line.outline;
    }

    // The way an object or a node has gone, to now or to where it is told to stop: whole steps of it kept, the part of one
    // found anew. A node's is kept in the world, and seen each moment as the camera is then.
    std::expected<const Outline*, std::string> traced(std::size_t object, double time) {
        Tracing& trace = *combining_.traces[object];
        const double moment = stage_.moment_of(object, time);
        const double end = std::max(trace.from, trace.until ? std::min(moment, *trace.until) : moment);
        if (trace.node.empty() && end == trace.drawn) return &trace.outline;  // a node's is seen anew: the camera moves
        const auto whole = static_cast<std::size_t>(std::min(std::floor((end - trace.from) / step_of_a_way), 120'000.0));
        const auto at = [&](std::size_t step) { return trace.from + static_cast<double>(step) * step_of_a_way; };
        while (trace.reached.size() < whole) {
            const double from = at(trace.reached.size()), to = at(trace.reached.size() + 1);
            if (auto found = trace.node.empty() ? way(object, from, to, trace.way) : world_way(object, from, to, trace.world); !found)
                return std::unexpected(found.error());
            trace.reached.push_back(trace.node.empty() ? trace.way.size() : trace.world.size());
        }
        trace.last.clear(), trace.last_world.clear();
        if (end > at(whole))
            if (auto found = trace.node.empty() ? way(object, at(whole), end, trace.last) : world_way(object, at(whole), end, trace.last_world); !found)
                return std::unexpected(found.error());
        const std::size_t kept = whole ? trace.reached[whole - 1] : 0;
        trace.outline.clear();
        if (!trace.node.empty()) {
            if (auto made = ribbon(object, time, kept); !made) return std::unexpected(made.error());
            return &trace.outline;
        }
        const auto line = [&](const Curve<Vec2>& curve) { trace.outline.cubics.push_back({curve.start, curve.control1, curve.control2, curve.end}); };
        for (std::size_t index = 0; index < kept; ++index) line(trace.way[index]);
        for (const Curve<Vec2>& curve : trace.last) line(curve);
        // A contour where one curve does not begin where the one before ended: it was out of sight between them.
        for (std::size_t index = 0, begun = 0; index < trace.outline.cubics.size(); ++index)
            if (index + 1 == trace.outline.cubics.size() || trace.outline.cubics[index].end != trace.outline.cubics[index + 1].start) {
                trace.outline.contours.push_back({0, trace.outline.contours.size(), begun, index + 1 - begun, false});
                begun = index + 1;
            }
        trace.drawn = end;
        return &trace.outline;
    }
    // An object's way from one moment to another: where it stands on the plane.
    std::expected<void, std::string> way(std::size_t object, double from, double to, std::vector<Curve<Vec2>>& out) {
        const Tracing& trace = *combining_.traces[object];
        std::string why;
        // (None: it is not on the stage, or out of sight.)
        const auto at = [&](double time) -> std::optional<Vec2> {
            const double moment = stage_.moment_of(trace.of, time);
            if (!why.empty() || !stage_.cast.track_of[trace.of] || !stage_.cast.on_stage(trace.of, seconds(moment))) return std::nullopt;
            auto there = place(trace.of, time);
            if (!there) {
                why = there.error();
                return std::nullopt;
            }
            if (!there->seen) return std::nullopt;
            return carried(there->at, combining_.pinned[trace.of], combining_.pinned[object], time);
        };
        fitted<Vec2>(at, from, at(from), to, at(to), 0, way_tolerance, out);
        if (!why.empty()) return std::unexpected(why);
        return {};
    }
    // A node's way from one moment to another: where it is in the world.
    std::expected<void, std::string> world_way(std::size_t object, double from, double to, std::vector<Curve<Vec3>>& out) {
        const Tracing& trace = *combining_.traces[object];
        std::string why;
        const auto at = [&](double time) -> std::optional<Vec3> {
            if (!why.empty()) return std::nullopt;
            const auto there = combining_.sights.place(trace.node, stage_.turned_back(time));
            at_.reset();
            if (!there) {
                why = there.error();
                return std::nullopt;
            }
            return *there;
        };
        fitted<Vec3>(at, from, at(from), to, at(to), 0, world_tolerance, out);
        if (!why.empty()) return std::unexpected(why);
        return {};
    }
    // A node's way as the camera of the moment sees it: its curves' points seen, walked a couple of pixels at a time, and
    // drawn as a ribbon as wide as each place is near, round at its ends. Where it goes behind the eye, it breaks off.
    std::expected<void, std::string> ribbon(std::size_t object, double time, std::size_t kept) {
        Tracing& trace = *combining_.traces[object];
        const bool pinned = combining_.pinned[object];
        const double moment = stage_.turned_back(time);
        trace.along.clear(), trace.half.clear();
        std::optional<Vec3> reached;  // where the piece being drawn ends in the world
        const auto take = [&](const Curve<Vec3>& curve) -> std::expected<void, std::string> {
            std::array<Sight, 4> seen;
            const std::array<Vec3, 4> points{curve.start, curve.control1, curve.control2, curve.end};
            for (std::size_t index = 0; index < 4; ++index) {
                const auto sight = combining_.sights.see(points[index], moment);
                if (!sight) return std::unexpected(sight.error());
                seen[index] = *sight;
            }
            const bool visible = std::ranges::all_of(seen, [](const Sight& one) { return one.seen; });
            if (!visible || (reached && !(*reached == curve.start))) flush(trace);
            reached.reset();
            if (!visible) return {};
            const Curve<Vec2> flat{carried(seen[0].at, true, pinned, time), carried(seen[1].at, true, pinned, time), carried(seen[2].at, true, pinned, time),
                                   carried(seen[3].at, true, pinned, time)};
            const double length = std::sqrt(squared(sub(flat.control1, flat.start))) + std::sqrt(squared(sub(flat.control2, flat.control1))) +
                                  std::sqrt(squared(sub(flat.end, flat.control2)));
            const int steps = std::clamp(static_cast<int>(std::ceil(length / 3)), 1, 64);
            const double from = seen[0].first / seen[0].depth, to = seen[3].first / seen[3].depth;  // as near as each end is
            for (int step = trace.along.empty() ? 0 : 1; step <= steps; ++step) {
                const double u = static_cast<double>(step) / steps;
                const Vec2 there = on(flat, u);
                const double half = trace.width / 2 * (from + (to - from) * u);
                trace.along.push_back(there), trace.half.push_back(half);
            }
            reached = curve.end;
            return {};
        };
        for (std::size_t index = 0; index < kept; ++index)
            if (auto done = take(trace.world[index]); !done) return done;
        for (const Curve<Vec3>& curve : trace.last_world)
            if (auto done = take(curve); !done) return done;
        flush(trace);
        at_.reset();  // a camera that follows a node moves the playback to see
        return {};
    }
    // The ribbon along the points taken (mlibs.geom's), as one closed contour of cubics.
    static void flush(Tracing& trace) {
        Contoured out{trace.outline};
        geom::ribbon(std::span<const Vec2>(trace.along), std::span<const double>(trace.half), out);
        trace.along.clear(), trace.half.clear();
    }

    // A morph made ready: from what its object shows as the step begins, into what it becomes — a combination's outline
    // as the step ends, or the shape itself.
    std::expected<void, std::string> prepare(Morphing& morph) {
        if (morph.ready) return {};
        const PreparedSegment& planned = combining_.plan.segments()[morph.segment];
        const double start = planned.start.count(), end = start + planned.options.duration.count();
        const FrameRequirements needs = planned.animation.requirements();
        std::vector<FramePart> parts(needs.parts), shaped;
        std::vector<ShapeCubic> cubics(needs.cubics);
        std::vector<double> values(needs.values);
        auto source = planned.animation.sample(0, {parts, cubics, values});
        if (!source) return std::unexpected(source.error().text());
        if (morph.before.is != Source::Is::own) {
            const auto outline = of(morph.before, start);
            if (!outline) return std::unexpected(outline.error());
            shaped.assign(source->parts.begin(), source->parts.end());
            shaped.front().info.first_contour = 0, shaped.front().info.contour_count = (*outline)->contours.size(), shaped.front().info.base = {};
            source->parts = shaped;
            source->contours = (*outline)->contours;
            source->cubics = (*outline)->cubics;
            source->ends = {};
        }
        Snapshot target = planned.animation.to();
        if (morph.target != none) {
            const auto outline = related(morph.target, end);
            if (!outline) return std::unexpected(outline.error());
            morph.leaves = **outline;
            auto made = captured(combining_.registry, target, morph.leaves);
            if (!made) return std::unexpected(made.error());
            target = std::move(*made);
        }
        MorphOptions options;
        options.shape.max_input_segments = 4096, options.shape.max_output_segments = 16384;
        auto plan = PreparedObjectAnimation::retarget(*source, std::move(target), options);
        if (!plan) return std::unexpected(plan.error().text());
        morph.plan = std::move(*plan);
        const FrameRequirements requirements = morph.plan.requirements();
        morph.parts.resize(requirements.parts), morph.cubics.resize(requirements.cubics), morph.values.resize(requirements.values);
        morph.ready = true;
        return {};
    }

    // A combination's outline at `time`, in its object's space: found again only when an operand's outline there has changed.
    // It is found on the outlines' own curves, so it is the same however near it is seen.
    std::expected<const Outline*, std::string> combined(std::size_t object, double time) {
        Combination& combination = *combining_.combinations[object];
        if (combination.asked == combining_.asked && combination.time == time) return &combination.outline;
        const geom::Affine view = stage_.view(stage_.turned_back(time));
        std::size_t slot = 0;
        for (const auto& operand : combination.of)
            for (const std::size_t one : operand)
                if (auto gathered = gather(one, time, object, view, combination.now[slot++]); !gathered) return std::unexpected(gathered.error());
        const auto seen_now = [&] {
            combination.asked = combining_.asked, combination.time = time;
            return &combination.outline;
        };
        if (combination.found && combination.now == combination.kept) return seen_now();

        // (Refused part way, what was filled is of this moment and `kept` of the last: found anew the next time.)
        const auto refused = [&](const std::string& why) {
            combination.found = false;
            return std::unexpected(std::format("`{}`: {}", combination.id, why));
        };
        slot = 0;
        for (std::size_t name = 0; name < combination.of.size(); ++name) {
            const std::size_t first = slot;
            bool changed = false;
            for (std::size_t one = 0; one < combination.of[name].size(); ++one, ++slot) {
                if (combination.found && combination.now[slot] == combination.kept[slot]) continue;
                auto filled = geom::region_of(combination.now[slot], geom::FillRule::nonzero);
                if (!filled) return refused(filled.error());
                combination.filled[slot] = std::move(*filled), changed = true;
            }
            if (!changed) continue;
            // An operand of many objects (a split text's letters) is all of them together.
            auto together = geom::combine(std::span(combination.filled).subspan(first, slot - first), geom::Combine::unite);
            if (!together) return refused(together.error());
            combination.together[name] = std::move(*together);
        }
        const auto whole = geom::combine(combination.together, combination.how);
        if (!whole) return refused(whole.error());
        cubics_of(*whole, combination.outline);
        combination.kept.swap(combination.now);
        combination.found = true;
        ++combining_.combined;
        return seen_now();
    }

    // The frame of an object's track at a moment (the playback put there when it is not).
    std::expected<EngineFrame, std::string> read(std::size_t object, double moment) {
        if (at_ != moment) {
            if (auto sought = seek_(seconds(moment)); !sought) return std::unexpected(sought.error());
            at_ = moment;
        }
        auto frame = engine_.frame(playback_, *stage_.cast.track_of[object]);
        if (!frame) return std::unexpected(frame.error().text());
        return *frame;
    }

    // The program's one course at a moment (a loop plays it again and again).
    [[nodiscard]] double natural(double moment) const noexcept {
        const TimeMap* map = combining_.plan.time_map();
        if (!map) return moment;
        const auto mapped = sample_time(*map, seconds(0), combining_.plan.natural_duration(), seconds(moment));
        return mapped ? mapped->position.count() : -1;
    }

private:
    // Where an operand is at `time`, as it is drawn, in the space of the combination `into`. None of it before it is on
    // the stage. What was there is written over: an outline as many contours as before takes no memory.
    std::expected<void, std::string> gather(std::size_t object, double time, std::size_t into, const geom::Affine& view, geom::Region& out) {
        std::size_t count = 0;
        const double moment = stage_.moment_of(object, time);
        if (!stage_.cast.track_of[object] || !stage_.cast.on_stage(object, seconds(moment))) return out.contours.clear(), std::expected<void, std::string>{};
        const bool pinned = combining_.pinned[into];
        const Vec2 origin = combining_.combinations[into]->origin;
        auto found = frame(object, time);
        if (!found) return std::unexpected(found.error());
        const FrameView& geometry = found->geometry;
        // The view moves what is not pinned: seen from where the combination is drawn.
        std::optional<geom::AffineD> through;
        if (combining_.pinned[object] != pinned) {
            const geom::AffineD by{view.a, view.b, view.c, view.d, view.e, view.f};
            through = pinned ? std::optional(by) : by.inverse();
        }
        std::vector<std::array<double, 6>>& world = combining_.shown[object].world;
        world.resize(geometry.parts.size());
        for (std::size_t part = 0; part < geometry.parts.size(); ++part) {
            const std::array<double, 6> m = geometry.parts[part].local.matrix();
            const std::size_t parent = geometry.parts[part].info.parent;
            if (parent < part) {
                const auto& o = world[parent];
                world[part] = {o[0] * m[0] + o[2] * m[1],        o[1] * m[0] + o[3] * m[1],
                               o[0] * m[2] + o[2] * m[3],        o[1] * m[2] + o[3] * m[3],
                               o[0] * m[4] + o[2] * m[5] + o[4], o[1] * m[4] + o[3] * m[5] + o[5]};
            } else {
                world[part] = m;
            }
            const std::array<double, 6>& w = world[part];
            const auto placed = [&](Vec2 p) {
                double x = w[0] * p.x + w[2] * p.y + w[4], y = w[1] * p.x + w[3] * p.y + w[5];
                if (through) {
                    const auto [across, down] = through->apply(x, y);
                    x = across, y = down;
                }
                return geom::Vec2d{x - origin.x, y - origin.y};
            };
            const MorphPartInfo& info = geometry.parts[part].info;
            for (std::size_t index = info.first_contour; index < info.first_contour + info.contour_count; ++index) {
                const MorphContourInfo& contour = geometry.contours[index];
                const auto cubics = geometry.cubics.subspan(contour.first_cubic, contour.cubic_count);
                if (cubics.empty()) continue;
                if (count == out.contours.size()) out.contours.emplace_back();
                geom::Contour& drawn = out.contours[count];
                drawn.from = placed(cubics.front().start), drawn.edges.clear();
                auto from = drawn.from;
                for (const ShapeCubic& cubic : cubics) {
                    const geom::Edge edge{.kind = geom::Edge::Kind::cubic, .to = placed(cubic.end), .first = placed(cubic.control1), .second = placed(cubic.control2)};
                    if (edge.to == from && edge.first == from && edge.second == from) continue;  // of no length
                    drawn.edges.push_back(edge), from = edge.to;
                }
                if (!(from == drawn.from)) drawn.edges.push_back({.kind = geom::Edge::Kind::line, .to = drawn.from});
                count += !drawn.edges.empty();
            }
        }
        out.contours.resize(count);
        return {};
    }

    // The frame with `outline` for its one part's own (none: the engine's), squashed as its part is, and standing at
    // `place` (none: where its steps have it); out of sight, nothing of it.
    void replace(std::size_t object, EngineFrame& frame, const Outline* outline, const std::optional<Place>& place) {
        Held::Shown& shown = combining_.shown[object];
        FrameView& view = frame.geometry;
        shown.parts.assign(view.parts.begin(), view.parts.end());
        FramePart& part = shown.parts.front();
        if (place) {
            part.local.tx = place->at.x, part.local.ty = place->at.y;
            part.local.sx *= place->scale, part.local.sy *= place->scale;
        }
        view.parts = shown.parts;
        if (place && !place->seen) {
            for (FramePart& one : shown.parts) one.info.first_contour = 0, one.info.contour_count = 0, one.info.base = {};
            view.contours = {}, view.cubics = {}, view.ends = {}, view.reshaped = true;
            return;
        }
        if (!outline) return;
        part.info.first_contour = 0, part.info.contour_count = outline->contours.size(), part.info.base = {};
        const Outline* drawn = outline;
        if (const auto squash = view.value(0, ch::squash.id); squash && !part.info.deformers.empty() && ((*squash)[0] != 1 || (*squash)[1] != 1)) {
            double bottom = 0;  // about where the outline as it stands touches down
            for (const ShapeCubic& cubic : outline->cubics)
                bottom = std::max({bottom, cubic.start.y, cubic.control1.y, cubic.control2.y});
            shown.squashed.assign(outline->contours, outline->cubics);
            deform_points(DeformKind::scale, {0, bottom}, {(*squash)[0], (*squash)[1]}, shown.squashed.cubics);
            drawn = &shown.squashed;
        }
        view.contours = drawn->contours;
        view.cubics = drawn->cubics;
        view.ends = {};
        view.reshaped = true;
    }

    Held& combining_;
    Engine& engine_;
    PlaybackRef playback_;
    const Stage& stage_;
    const Stage::Seek& seek_;
    std::optional<double>& at_;
};

// The document's morphs, by each step's pointer: a segment's is found by its labels.
std::map<std::string, std::pair<std::string, std::string>> morphs_of(const Document& document) {
    std::map<std::string, std::pair<std::string, std::string>> into;  // a morph's pointer → the object and what it becomes
    const auto collect = [&](this const auto& self, const StepSpec& step) -> void {
        if (step.kind == StepKind::morph) into[step.where] = {step.object, step.into};
        for (const auto& item : step.items) self(item);
    };
    collect(document.program);
    return into;
}

// Whether an object's outline is one its relations make.
bool found_outline(const ObjectSpec& object) {
    return object.shape.kind == ShapeKind::combine || object.shape.kind == ShapeKind::line || object.shape.kind == ShapeKind::trace;
}

// A stage's relations, asked for its frames.
class StageLinks final : public Linked {
public:
    Held held;
    std::expected<EngineFrame, std::string> frame(const Stage& stage, Engine& engine, PlaybackRef playback, std::size_t object, double time, const Stage::Seek& seek,
                                                  std::optional<double>& at) override {
        ++held.asked;
        Finder finder{held, engine, playback, stage, seek, at};
        return finder.frame(object, time);
    }
    std::size_t combined() const noexcept override { return held.combined; }
};

std::expected<std::shared_ptr<Linked>, Problems> made(const LinkContext& context) {
    const auto& [document, plan, engine, playback, stage, seek, sights] = context;
    const std::vector<ObjectSpec>& objects = document.objects;
    auto made_for = std::make_shared<StageLinks>();
    Held* held = &made_for->held;
    held->plan = plan;
    held->sights = sights;
    held->segments.resize(plan.segments().size());
    held->combinations.resize(objects.size());
    held->lines.resize(objects.size());
    held->traces.resize(objects.size());
    held->takings.resize(objects.size());
    held->shown.resize(objects.size());
    held->stood.resize(objects.size());
    held->asked = 1;  // the morphs are made in one
    Problems problems;
    const auto index_of = [&](const std::string& id) { return static_cast<std::size_t>(std::ranges::find(objects, id, &ObjectSpec::id) - objects.begin()); };
    // A name is an object's, or else a node's of the world (the reader has seen that it is one).
    const auto ref = [&](const std::string& name, Vec2 place) {
        if (name.empty()) return Ref{.object = none, .node = {}, .at = place};
        const std::size_t found = index_of(name);
        return found < objects.size() ? Ref{.object = found, .node = {}, .at = {}} : Ref{.object = none, .node = name, .at = {}};
    };
    bool seen_needed = false;
    const auto needs_sight = [&](const Ref& one) { seen_needed = seen_needed || !one.node.empty(); };
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const ObjectSpec& object = objects[index];
        const ShapeSpec& shape = object.shape;
        held->pinned.push_back(object.pinned);
        if (object.taken) {
            Taking taking{.taken = *object.taken, .of = {}};
            for (std::size_t coordinate = 0; coordinate < 2; ++coordinate)
                if (!object.taken->of[coordinate].empty()) taking.of[coordinate] = ref(object.taken->of[coordinate], {}), needs_sight(taking.of[coordinate]);
            seen_needed = seen_needed || !object.taken->node.empty();
            held->takings[index] = std::move(taking);
        }
        if (shape.kind == ShapeKind::line) {
            Lining line{.ends = {ref(shape.ends[0].name, shape.ends[0].at), ref(shape.ends[1].name, shape.ends[1].at)}, .outline = {}};
            needs_sight(line.ends[0]), needs_sight(line.ends[1]);
            held->lines[index] = std::move(line);
        }
        if (shape.kind == ShapeKind::trace) {
            Tracing trace;
            trace.of = shape.trace.node ? none : index_of(shape.trace.of), trace.node = shape.trace.node ? shape.trace.of : std::string();
            trace.from = shape.trace.from, trace.until = shape.trace.until, trace.width = shape.trace.width;
            seen_needed = seen_needed || shape.trace.node;
            const auto marked = [&](const std::string& name, const std::string& field) -> std::optional<double> {
                if (name.empty()) return std::nullopt;
                const auto found = std::ranges::find(plan.markers(), name, &ProgramMarker::name);
                if (found == plan.markers().end()) {
                    problems.push_back({std::format("/objects/{}/shape/trace/{}", shape.written, field), std::format("no marker `{}` in the program", name)});
                    return std::nullopt;
                }
                return found->time.count();
            };
            if (const auto from = marked(shape.trace.from_marker, "from")) trace.from = *from;
            if (const auto until = marked(shape.trace.until_marker, "until")) trace.until = *until;
            held->traces[index] = std::move(trace);
        }
        if (shape.kind != ShapeKind::combine) continue;
        Combination combination{.how = shape.how, .id = object.id, .origin = shape.origin, .of = {}, .now = {}, .kept = {}, .filled = {}, .together = {}, .outline = {}};
        std::size_t count = 0;
        for (const auto& name : shape.of) count += combination.of.emplace_back(objects_of(objects, name)).size();
        combination.now.resize(count, {{}, {"outline"}}), combination.kept = combination.now, combination.filled.resize(count);
        combination.together.resize(shape.of.size());
        held->combinations[index] = std::move(combination);
    }
    if (seen_needed && !sights) return std::unexpected(Problems{{"/world", "a node is seen through a camera, by a host with a 3D scene (hanim.studio)"}});
    if (!problems.empty()) return std::unexpected(std::move(problems));
    const auto into = morphs_of(document);

    // Every track walked: what each segment shows, and the morphs that have a found outline at an end. The morph of one
    // plan (a loop's later courses replay the first's) is one.
    std::vector<std::shared_ptr<Morphing>> morphs;
    std::map<const void*, std::shared_ptr<Morphing>> planned_once;
    for (std::size_t object = 0; object < objects.size(); ++object) {
        if (!stage.cast.track_of[object]) continue;
        const auto& track = plan.tracks()[*stage.cast.track_of[object]];
        Source shows;
        if (found_outline(objects[object])) shows = {.is = Source::Is::live, .object = object, .from = {}};
        for (std::size_t index = track.first_segment; index < track.first_segment + track.segment_count; ++index) {
            const PreparedSegment& planned = plan.segments()[index];
            Segment& segment = held->segments[index];
            segment.source = shows;
            std::size_t target = none;
            for (std::size_t node = planned.node; node != invalid_program_index; node = plan.nodes()[node].parent)
                if (const auto found = into.find(plan.nodes()[node].label); found != into.end()) {
                    target = index_of(found->second.second);
                    break;
                }
            if (target == none) continue;
            const bool to_found = found_outline(objects[target]);
            if (shows.is == Source::Is::own && !to_found) continue;
            auto& morph = planned_once[planned.animation.identity()];
            if (!morph) {
                morph = std::make_shared<Morphing>();
                morph->segment = index, morph->object = object, morph->target = to_found ? target : none;
                morph->start = planned.start.count();
                morph->before = shows;
                morphs.push_back(morph);
            }
            segment.morph = morph;
            shows = {};
            if (to_found) shows = {.is = Source::Is::kept, .object = none, .from = morph};
        }
    }

    // Each prepared now, so that a moment asked for later has nothing left to make: what cannot be morphed is said here.
    auto registry = ObjectRegistry::make();
    if (!registry) return std::unexpected(Problems{{"/program", std::string(describe(registry.error()).text)}});
    held->registry = std::move(*registry);
    std::optional<double> at;
    Finder finder{*held, engine, playback, stage, seek, at};
    for (const auto& morph : morphs)
        if (auto ready = finder.prepare(*morph); !ready)
            return std::unexpected(Problems{{plan.nodes()[plan.segments()[morph->segment].node].label,
                                             std::format("`{}` cannot be morphed: {}", objects[morph->object].id, ready.error())}});
    return made_for;
}

using Json = nlohmann::json;

void fields(const Json& value, const std::string& where, std::initializer_list<std::string_view> allowed, Problems& problems) {
    for (auto item = value.begin(); item != value.end(); ++item)
        if (const std::string key = item.key(); std::ranges::find(allowed, std::string_view(key)) == allowed.end()) {
            std::string names;
            for (const auto name : allowed) names += std::format("{}{}", names.empty() ? "" : ", ", name);
            problems.push_back({where + "/" + key, std::format("`{}` is not a field here (fields: {})", key, names)});
        }
}
bool pair_of_numbers(const Json& value, Vec2& out) {
    if (!value.is_array() || value.size() != 2 || !value[0].is_number() || !value[1].is_number()) return false;
    const Vec2 read{value[0].get<double>(), value[1].get<double>()};
    if (!(std::abs(read.x) <= 1e5 && std::abs(read.y) <= 1e5)) return false;
    out = read;
    return true;
}

// What others' outlines make together: which way, and of which. Whether they are there is the document's to say.
void read_combination(const Json& value, const std::string& where, ShapeSpec& shape, Problems& problems) {
    constexpr std::string_view form = "{\"how\": \"subtract\", \"of\": [\"card\", \"lens\"]}: two objects or more, `subtract` taking each later one from the first";
    if (!value.is_object()) return problems.push_back({where, std::format("a combination is {}", form)});
    fields(value, where, {"how", "of", "keep"}, problems);
    const std::string said = value.contains("how") && value["how"].is_string() ? value["how"].get<std::string>() : std::string();
    if (const auto how = geom::combine_named(said)) shape.how = *how;
    else problems.push_back({where + (value.contains("how") ? "/how" : ""), std::format("`how` is one of {}", geom::combine_names)});
    if (value.contains("keep")) {
        if (value["keep"].is_boolean()) shape.keep = value["keep"].get<bool>();
        else problems.push_back({where + "/keep", "true or false"});
    }
    if (!value.contains("of") || !value["of"].is_array() || value["of"].size() < 2 || value["of"].size() > 64)
        return problems.push_back({where + (value.contains("of") ? "/of" : ""), std::format("`of` names two objects or more (64 at most): {}", form)});
    for (std::size_t index = 0; index < value["of"].size(); ++index) {
        const std::string at = std::format("{}/of/{}", where, index);
        const Json& name = value["of"][index];
        if (!name.is_string() || name.get<std::string>().empty()) problems.push_back({at, "a nonempty string"});
        else if (std::ranges::find(shape.of, name.get<std::string>()) != shape.of.end()) problems.push_back({at, std::format("`{}` twice: each object is named once", name.get<std::string>())});
        else shape.of.push_back(name.get<std::string>());
    }
}

void read_line(const Json& value, const std::string& where, ShapeSpec& shape, Problems& problems) {
    constexpr std::string_view form = "a line is [\"dot\", \"pen\"]: its two ends, each an object or a node of the world by its id, or a place [x, y]";
    if (!value.is_array() || value.size() != 2) return problems.push_back({where, std::string(form)});
    for (std::size_t end = 0; end < 2; ++end) {
        if (value[end].is_string() && !value[end].get<std::string>().empty()) shape.ends[end].name = value[end].get<std::string>();
        else if (!pair_of_numbers(value[end], shape.ends[end].at)) problems.push_back({std::format("{}/{}", where, end), std::string(form)});
    }
}

void read_trace(const Json& value, const std::string& where, ShapeSpec& shape, Problems& problems) {
    constexpr std::string_view form = "a trace is {\"of\": \"pen\", \"from\": 0.5, \"until\": \"drawn\"}: the way that object has gone from a moment on (seconds, or a marker's name; 0 when not said) to now or to `until`";
    if (!value.is_object()) return problems.push_back({where, std::string(form)});
    fields(value, where, {"of", "from", "until"}, problems);
    if (value.contains("of") && value["of"].is_string()) shape.trace.of = value["of"].get<std::string>();
    if (shape.trace.of.empty()) problems.push_back({where, std::string(form)});
    const auto moment = [&](const char* key, std::string& marker) -> std::optional<double> {
        if (!value.contains(key)) return std::nullopt;
        const Json& given = value[key];
        if (given.is_string() && !given.get<std::string>().empty()) marker = given.get<std::string>();
        else if (given.is_number() && given.get<double>() >= 0 && given.get<double>() <= 3600) return given.get<double>();
        else problems.push_back({std::format("{}/{}", where, key), "a moment: seconds (0 … 3600), or a marker's name"});
        return std::nullopt;
    };
    shape.trace.from = moment("from", shape.trace.from_marker).value_or(0);
    shape.trace.until = moment("until", shape.trace.until_marker);
    if (shape.trace.until && shape.trace.from_marker.empty() && *shape.trace.until <= shape.trace.from) problems.push_back({where + "/until", "`until` is later than `from`"});
}

Problems read_shape(std::string_view kind, std::string_view text, const std::string& where, ShapeSpec& shape) {
    const Json value = Json::parse(text, nullptr, false);
    Problems problems;
    if (kind == "combine") read_combination(value, where, shape, problems);
    else if (kind == "line") read_line(value, where, shape, problems);
    else read_trace(value, where, shape, problems);
    return problems;
}

// An `at` taken from others: where a node is seen, or one coordinate or both from an object or a node.
Problems read_taken(std::string_view text, const std::string& where, Taken& taken, Vec2& at) {
    constexpr std::string_view form = "an `at` taken from others is {\"node\": \"spark\", \"size\": 1, \"plus\": [0, -20]} (where a node of the world is seen), or [x, y] with a coordinate "
                                      "taken: [520, {\"y\": \"dot\", \"plus\": 0}]";
    const Json value = Json::parse(text, nullptr, false);
    Problems problems;
    if (value.is_object()) {
        fields(value, where, {"node", "size", "plus"}, problems);
        if (value.contains("node") && value["node"].is_string()) taken.node = value["node"].get<std::string>();
        if (taken.node.empty()) problems.push_back({where, std::string(form)});
        if (value.contains("size")) {
            if (value["size"].is_number() && value["size"].get<double>() >= 0 && value["size"].get<double>() <= 1) taken.size = value["size"].get<double>();
            else problems.push_back({where + "/size", "how much as near as it is it shows: 0 … 1 (0: as written; 1: as a thing in space)"});
        }
        if (value.contains("plus") && !pair_of_numbers(value["plus"], taken.plus)) problems.push_back({where + "/plus", "how far from there: [x, y]"});
        return problems;
    }
    if (!value.is_array() || value.size() != 2) return {{where, std::string(form)}};
    for (std::size_t coordinate = 0; coordinate < 2; ++coordinate) {
        const std::string here = std::format("{}/{}", where, coordinate);
        const Json& one = value[coordinate];
        double& number = coordinate == 0 ? at.x : at.y;
        if (one.is_number() && std::abs(one.get<double>()) <= 1e5) {
            number = one.get<double>();
            continue;
        }
        if (!one.is_object() || one.contains("x") == one.contains("y")) {
            problems.push_back({here, "a number, or {\"x\": \"pen\"} or {\"y\": \"dot\"} (whose coordinate), with `plus` to stand off it"});
            continue;
        }
        fields(one, here, {"x", "y", "plus"}, problems);
        const char* axis = one.contains("x") ? "x" : "y";
        if (one[axis].is_string() && !one[axis].get<std::string>().empty()) taken.of[coordinate] = one[axis].get<std::string>(), taken.axis[coordinate] = one.contains("x") ? 0 : 1;
        else problems.push_back({here + "/" + axis, "an object's or a node's id"});
        if (one.contains("plus")) {
            double& plus = coordinate == 0 ? taken.plus.x : taken.plus.y;
            if (one["plus"].is_number() && std::abs(one["plus"].get<double>()) <= 1e5) plus = one["plus"].get<double>();
            else problems.push_back({here + "/plus", "a number"});
        }
    }
    return problems;
}

// The steps and what they move: an object whose place or coordinate is taken is not moved there by its own, and a line
// and a trace lie where what they are found from does.
void check_steps(const std::vector<ObjectSpec>& objects, const StepSpec& step, Problems& problems) {
    for (const auto& item : step.items) check_steps(objects, item, problems);
    std::vector<std::string_view> named;
    if (!step.object.empty()) named.push_back(step.object);
    if (!step.with.empty()) named.push_back(step.with);
    for (const auto& id : step.objects) named.push_back(id);
    if (named.empty()) return;
    const std::string_view kind = step_name(step.kind);
    const auto is = [&](std::initializer_list<std::string_view> kinds) { return std::ranges::find(kinds, kind) != kinds.end(); };
    for (const std::string_view id : named) {
        const auto found = std::ranges::find(objects, id, &ObjectSpec::id);
        if (found == objects.end()) continue;
        if (found->shape.kind == ShapeKind::trace && found->shape.trace.node && (kind == "write_in" || kind == "unwrite")) {
            problems.push_back({step.where, std::format("`{}` is a node's way, a ribbon drawn as it goes: it has no stroke to write in (fade it, or trace from later)", id)});
            continue;
        }
        if (found->shape.kind == ShapeKind::line || found->shape.kind == ShapeKind::trace) {
            if (!is({"fade_in", "fade_out", "fade_to", "fill_to", "write_in", "unwrite", "morph", "flash", "blink"}))
                problems.push_back({step.where, std::format("`{}` is a {}: it lies where what it is found from does, so `{}` does not move it (fade it, write it in, morph it; or move what it is found from)", id,
                                                            found->shape.kind == ShapeKind::line ? "line" : "trace", kind)});
            continue;
        }
        if (!found->taken) continue;
        // Which coordinates the step moves.
        bool across = is({"move_to", "arc_to", "swap", "reorder", "orbit"});
        bool down = across || is({"rise_in", "rise_out", "sink_in", "sink_out", "drop", "drop_in", "bounce", "bob"});
        if (is({"move_by", "shake", "nudge", "slide_in", "slide_out"})) across = step.vector.x != 0, down = down || step.vector.y != 0;
        const bool x = across && found->taken->takes(0), y = down && found->taken->takes(1);
        if (!x && !y) continue;
        const std::string& from = !found->taken->node.empty() ? found->taken->node : found->taken->of[x ? 0 : 1];
        problems.push_back({step.where, std::format("`{}` moves {}, which `{}` takes from `{}`: move `{}` instead{}", kind, x && y ? "x and y" : x ? "x" : "y", id, from, from,
                                                    x && y ? "" : std::format(", or move_by {} alone", x ? "[0, dy]" : "[dx, 0]"))});
    }
}

// Once every object is read: what each names is there, none is found from itself, nothing moves what is taken; where the
// first of each combination stands (its origin).
// What is drawn only inside another's outline (`inside`): the objects its name stands for, an object each, and no ring of
// them. An outline is asked of what has one: a graph, a line and a trace have no inside.
void inside_of(Document& document, Problems& problems) {
    const std::vector<ObjectSpec>& objects = document.objects;
    document.insides.assign(objects.size(), {});
    // What a name may be: each object's id, a split text's once.
    std::vector<std::string_view> names;
    for (const ObjectSpec& object : objects) {
        const std::string_view name = std::string_view(object.id).substr(0, object.id.find('.'));
        if (!std::ranges::contains(names, name)) names.push_back(name);
    }
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const ObjectSpec& object = objects[index];
        if (object.inside.empty()) continue;
        const std::string at = std::format("/objects/{}/inside", object.shape.written);
        std::vector<std::size_t> found = objects_of(objects, object.inside);
        if (found.empty()) {
            const bool node = document.world && std::ranges::contains(document.world->nodes, object.inside, &NodeSpec::id);
            problems.push_back({at, node ? std::format("`{}` is a node of the world: it has no outline on the plane (name an object of `objects`)", object.inside)
                                         : std::format("no object `{}`: {}", object.inside, mlibs::names::nearest(object.inside, names))});
            continue;
        }
        const ShapeKind kind = objects[found.front()].shape.kind;
        if (kind == ShapeKind::graph || kind == ShapeKind::line || kind == ShapeKind::trace) {
            problems.push_back({at, std::format("`{}` is {}: it has no inside (give an object with an outline)", object.inside,
                                                kind == ShapeKind::graph ? "a graph" : kind == ShapeKind::line ? "a line" : "a trace")});
            continue;
        }
        document.insides[index] = std::move(found);
    }
    // A ring of them would draw nothing inside itself: each object is walked out once.
    std::vector<char> done(objects.size(), 0);
    for (std::size_t start = 0; start < objects.size(); ++start) {
        std::vector<std::size_t> way;
        std::size_t now = start;
        while (!done[now] && !document.insides[now].empty() && !std::ranges::contains(way, now)) way.push_back(now), now = document.insides[now].front();
        if (const auto begins = std::ranges::find(way, now); begins != way.end()) {
            std::string ring;
            for (auto step = begins; step != way.end(); ++step) ring += objects[*step].id + " inside ";
            problems.push_back({std::format("/objects/{}/inside", objects[now].shape.written),
                                std::format("a ring: {}{}. Nothing is drawn inside itself: leave one of them without `inside`", ring, objects[now].id)});
            document.insides.assign(objects.size(), {});
            return;
        }
        for (const std::size_t one : way) done[one] = 1;
    }
}

Problems check_links(Document& document) {
    std::vector<ObjectSpec>& objects = document.objects;
    Problems problems;
    const auto index_of = [&](std::string_view id) { return static_cast<std::size_t>(std::ranges::find(objects, id, &ObjectSpec::id) - objects.begin()); };
    const auto node_named = [&](std::string_view name) { return document.world && std::ranges::find(document.world->nodes, name, &NodeSpec::id) != document.world->nodes.end(); };
    const auto emitter_named = [&](std::string_view name) { return std::ranges::find(document.emitters, name, &EmitterSpec::id) != document.emitters.end(); };
    // What an object is found from: what its relations name; a morph into one with a found outline, from that.
    std::vector<std::vector<std::pair<std::size_t, bool>>> needs(objects.size());  // (the object, by a morph)
    bool sound = true;
    // A name that is to have a place: an object's (not of a line or a trace), or a node's.
    const auto placed_name = [&](std::size_t index, const std::string& name, const std::string& at) {
        const std::size_t found = index_of(name);
        if (found < objects.size() && node_named(name)) problems.push_back({at, std::format("`{}` names both an object and a node of the world: rename one", name)}), sound = false;
        else if (found < objects.size()) {
            if (objects[found].shape.kind == ShapeKind::line || objects[found].shape.kind == ShapeKind::trace)
                problems.push_back({at, std::format("`{}` is a {}: it has no one place", name, objects[found].shape.kind == ShapeKind::line ? "line" : "trace")}), sound = false;
            else needs[index].emplace_back(found, false);
        } else if (!node_named(name)) {
            problems.push_back({at, !objects_of(objects, name).empty() ? std::format("`{}` is a text split into letters: it has no one place (name a text that is not split)", name)
                                    : emitter_named(name)              ? std::format("`{}` is an emitter: it has no place (name the object it is on)", name)
                                                                       : std::format("no object or node `{}`", name)});
            sound = false;
        }
    };
    // A trace of a node: the way in the world, a ribbon in the colour its stroke says.
    for (ObjectSpec& object : objects) {
        TraceSpec& trace = object.shape.trace;
        if (object.shape.kind != ShapeKind::trace || !node_named(trace.of) || index_of(trace.of) < objects.size()) continue;
        trace.node = true;
        if (!object.stroke || object.fill) {
            problems.push_back({std::format("/objects/{}", object.shape.written), "a node's way is drawn as a ribbon in its stroke's colour and width: give it `stroke`, and no `fill`"});
            continue;
        }
        trace.width = object.stroke->width;
        object.fill = object.stroke->color, object.gradient = std::move(object.stroke_gradient);
        object.stroke.reset(), object.stroke_gradient.reset();
    }
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const ObjectSpec& object = objects[index];
        const ShapeSpec& shape = object.shape;
        const std::string where = std::format("/objects/{}", shape.written);
        if (shape.kind == ShapeKind::line || shape.kind == ShapeKind::trace) {
            const std::string_view what = shape.kind == ShapeKind::line ? "a line stands between its ends" : "a trace lies along the way gone";
            if (shape.placed) problems.push_back({where + "/at", std::format("{}: it has no `at` (move what it is found from)", what)});
            if (object.rotation != 0) problems.push_back({where + "/rotation", std::format("{}: it is not turned", what)});
            if (object.scale.x != 1 || object.scale.y != 1) problems.push_back({where + "/scale", std::format("{}: it is not scaled", what)});
            if (shape.kind == ShapeKind::line && (object.fill || !object.stroke)) problems.push_back({where, "a line is a stroke: give it `stroke`, and no `fill`"});
        }
        if (object.taken) {
            if (object.id.contains('.')) problems.push_back({where + "/at", "a text split into letters stands where it is written: take a place with a text that is not split"}), sound = false;
            const Taken& taken = *object.taken;
            if (!taken.node.empty()) {
                if (!node_named(taken.node))
                    problems.push_back({where + "/at/node", document.world ? std::format("no node `{}` in the world", taken.node) : "a node is of the `world`: this document has none"}), sound = false;
            }
            for (std::size_t coordinate = 0; coordinate < 2; ++coordinate)
                if (!taken.of[coordinate].empty()) placed_name(index, taken.of[coordinate], std::format("{}/at/{}", where, coordinate));
        }
        if (shape.kind == ShapeKind::line)
            for (std::size_t end = 0; end < 2; ++end)
                if (!shape.ends[end].name.empty()) placed_name(index, shape.ends[end].name, std::format("{}/shape/line/{}", where, end));
        if (shape.kind == ShapeKind::trace && !shape.trace.of.empty() && !shape.trace.node) placed_name(index, shape.trace.of, where + "/shape/trace/of");
        if (shape.kind != ShapeKind::combine) continue;
        if (shape.of.size() < 2) sound = false;  // said where it was read: there is nothing to find it from
        for (std::size_t of = 0; of < shape.of.size(); ++of) {
            const std::string at = std::format("{}/shape/combine/of/{}", where, of);
            const std::vector<std::size_t> found = objects_of(objects, shape.of[of]);
            if (found.empty()) {
                const std::string& name = shape.of[of];
                problems.push_back({at, node_named(name)      ? std::format("`{}` is a node of the world: it has no outline on the plane (name an object of `objects`)", name)
                                        : emitter_named(name) ? std::format("`{}` is an emitter: its particles have no outline (name an object of `objects`)", name)
                                                              : std::format("no object `{}`", name)});
                sound = false;
                continue;
            }
            for (const std::size_t one : found) {
                const ShapeKind kind = objects[one].shape.kind;
                if (kind == ShapeKind::graph || kind == ShapeKind::line || kind == ShapeKind::trace) {
                    problems.push_back({at, std::format("`{}` is {}, not an outline (draw the region as a `path`)", shape.of[of],
                                                        kind == ShapeKind::graph ? "a graph: lines on axes" : kind == ShapeKind::line ? "a line" : "a trace")});
                    sound = false;
                }
                needs[index].emplace_back(one, false);
            }
        }
    }
    inside_of(document, problems);
    for (std::size_t index = 0; index < document.emitters.size(); ++index)
        if (const std::size_t on = index_of(document.emitters[index].on); on < objects.size() && (objects[on].shape.kind == ShapeKind::line || objects[on].shape.kind == ShapeKind::trace))
            problems.push_back({std::format("/emitters/{}/on", index), "an emitter is carried by an object's place: a line and a trace have none (put it on an end, or on what is traced)"});
    for (const auto& [step, into] : morphs_of(document)) {
        const std::size_t from = index_of(into.first), to = index_of(into.second);
        if (from >= objects.size() || to >= objects.size()) continue;
        if (objects[to].taken)
            problems.push_back({step, std::format("`{}` takes its place from others: morph into one that stands where it is written (`{}` keeps what it takes itself)", into.second, into.first)});
        if (found_outline(objects[to])) needs[from].emplace_back(to, true);
    }
    check_steps(objects, document.program, problems);
    if (!sound) return problems;
    // No ring: nothing is found from itself.
    std::vector<char> seen(objects.size(), 0);  // 1: on the way down, 2: done
    std::vector<std::pair<std::size_t, bool>> way;
    const auto down = [&](this const auto& self, std::size_t index) -> bool {
        seen[index] = 1;
        for (const auto& [next, morphed] : needs[index]) {
            way.emplace_back(index, morphed);
            if (seen[next] == 1) {
                std::string ring;
                const auto begins = std::ranges::find(way, next, &std::pair<std::size_t, bool>::first);
                for (auto step = begins; step != way.end(); ++step) ring += std::format("{}{}", objects[step->first].id, step->second ? " (morphs into) → " : " → ");
                ring += objects[next].id;
                const auto at = std::ranges::find_if(begins, way.end(), [&](const auto& step) { return found_outline(objects[step.first]) || objects[step.first].taken; });
                const ObjectSpec& said = objects[at == way.end() ? next : at->first];
                problems.push_back({std::format("/objects/{}/{}", said.shape.written, said.shape.kind == ShapeKind::combine ? "shape/combine" : said.taken ? "at" : "shape"),
                                    std::format("a ring: {}. Nothing is found from itself: name another, or morph into a copy", ring)});
                return false;
            }
            if (!seen[next] && !self(next)) return false;
            way.pop_back();
        }
        seen[index] = 2;
        return true;
    };
    for (std::size_t index = 0; index < objects.size(); ++index)
        if (!seen[index] && !down(index)) return problems;
    // Where each combination stands: where the first of its `of` does (a split text: where the text does).
    std::vector<char> stands(objects.size(), 0);
    const auto where = [&](this const auto& self, std::size_t index) -> Vec2 {
        ObjectSpec& object = objects[index];
        if (object.shape.kind != ShapeKind::combine) return object.at;
        if (!stands[index]) {
            stands[index] = 1;
            const std::size_t one = objects_of(objects, object.shape.of.front()).front();
            const Vec2 own = self(one);
            // A split text's pieces stand about it, and remember where it does.
            object.shape.origin = objects[one].id == object.shape.of.front() ? own : objects[one].shape.origin;
            if (!object.shape.placed) object.at = object.shape.origin;
        }
        return object.at;
    };
    for (std::size_t index = 0; index < objects.size(); ++index) (void)where(index);
    // What others are found from (or carried by) is held where it stands, hidden or not. What a combination is made of is
    // not drawn itself, unless one that names it keeps it — and a hidden one that no step moves was never drawn.
    std::set<std::string_view> moving;
    const auto moved = [&](this const auto& self, const StepSpec& step) -> void {
        moving.insert(step.object), moving.insert(step.with);
        for (const auto& id : step.objects) moving.insert(id);
        for (const auto& item : step.items) self(item);
    };
    moved(document.program);
    document.held.assign(objects.size(), 0), document.stood_for.assign(objects.size(), 0);
    std::vector<char> combined(objects.size(), 0), kept(objects.size(), 0);
    const auto hold = [&](const std::string& name) {
        for (const std::size_t one : objects_of(objects, name)) document.held[one] = 1;
    };
    for (const ObjectSpec& object : objects) {
        for (const std::string& name : found_from(object)) hold(name);
        if (!object.inside.empty()) hold(object.inside);
        if (object.shape.kind == ShapeKind::combine)
            for (const auto& name : object.shape.of)
                for (const std::size_t one : objects_of(objects, name)) combined[one] = 1, kept[one] |= object.shape.keep;
    }
    for (const EmitterSpec& emitter : document.emitters)
        if (!emitter.on.empty()) hold(emitter.on);
    for (std::size_t index = 0; index < objects.size(); ++index)
        document.stood_for[index] = (combined[index] && !kept[index]) || (document.held[index] && objects[index].hidden && !moving.contains(objects[index].id));
    return problems;
}

}  // namespace

std::vector<std::size_t> objects_of(const std::vector<ObjectSpec>& objects, std::string_view name) {
    std::vector<std::size_t> found;
    for (std::size_t index = 0; index < objects.size(); ++index) {
        const std::string_view id = objects[index].id;
        if (id == name || (id.size() > name.size() && id.starts_with(name) && id[name.size()] == '.')) found.push_back(index);
    }
    return found;
}

std::vector<std::string> found_from(const ObjectSpec& object) {
    std::vector<std::string> names;
    if (object.shape.kind == ShapeKind::combine) names = object.shape.of;
    if (object.shape.kind == ShapeKind::line)
        for (const LineEnd& end : object.shape.ends)
            if (!end.name.empty()) names.push_back(end.name);
    if (object.shape.kind == ShapeKind::trace && !object.shape.trace.node) names.push_back(object.shape.trace.of);
    if (object.taken)
        for (const std::string& name : object.taken->of)
            if (!name.empty()) names.push_back(name);
    return names;
}

Links links() { return {.shape = read_shape, .at = read_taken, .check = check_links, .make = made}; }

}  // namespace hanim::document
