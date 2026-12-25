// A consumer of hanim alone: no renderer, UI, site or third-party geometry.
import std;
import hanim.core;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mlibs::testing;
using namespace mcpplibs::mtest;
using namespace hanim;

namespace { std::atomic<std::size_t> allocations{0}; }
void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (auto* p = std::malloc(size ? size : 1)) return p;
    std::abort();
}
void* operator new[](std::size_t size) { return ::operator new(size); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
constexpr double k = 0.5522847498307936; // four-cubic circle, input itself is a Bezier approximation
constexpr std::array<ShapeSegment, 2> triangle{{ShapeSegment::line({-1, 1}), ShapeSegment::line({1, 1})}};
constexpr std::array<ShapeSegment, 4> circle{{
    ShapeSegment::cubic({k, -1}, {1, -k}, {1, 0}),
    ShapeSegment::cubic({1, k}, {k, 1}, {0, 1}),
    ShapeSegment::cubic({-k, 1}, {-1, k}, {-1, 0}),
    ShapeSegment::cubic({-1, -k}, {-k, -1}, {0, -1})
}};
ShapeContour tri() { return {{0, -1}, triangle}; }
ShapeContour disk() { return {{0, -1}, circle}; }
std::vector<ShapeCubic> sample(const PreparedShapeMorph& plan, double progress) {
    std::vector<ShapeCubic> result(plan.segment_count());
    expect(plan.sample(progress, result).has_value());
    return result;
}
bool close(Vec2 a, Vec2 b, double epsilon = 1e-10) {
    return std::abs(a.x - b.x) <= epsilon && std::abs(a.y - b.y) <= epsilon;
}
bool same(const ShapeCubic& a, const ShapeCubic& b) {
    return a.start == b.start && a.control1 == b.control1 && a.control2 == b.control2 && a.end == b.end;
}
void connected(std::span<const ShapeCubic> curves) {
    expect(!curves.empty());
    for (std::size_t i = 0; i < curves.size(); ++i)
        expect(curves[i].end == curves[(i + 1) % curves.size()].start) << "single exactly closed contour";
}
double nearest(Vec2 p, std::span<const ShapeCubic> curves) {
    double best = std::numeric_limits<double>::infinity();
    for (const auto& c : curves) for (unsigned i = 0; i <= 256; ++i) {
        const auto q = c.point(static_cast<double>(i) / 256);
        const double dx = p.x - q.x, dy = p.y - q.y;
        best = std::min(best, dm::sqrt(dx * dx + dy * dy));
    }
    return best;
}
// Invert the monotone coordinates on each original quarter. This
// checks the actual Bezier locus to roundoff, rather than accepting a nearby
// sampled polygon or merely pinning our own normalized control output.
double circle_locus_error(Vec2 p) {
    double best = std::numeric_limits<double>::infinity();
    Vec2 start{0, -1};
    for (const auto& segment : circle) {
        const ShapeCubic original{start, segment.control1, segment.control2, segment.end};
        // Both coordinates are monotone. Near a tangent extremum one inverse
        // is ill-conditioned; the other remains a strong locus witness.
        for (unsigned axis = 0; axis < 2; ++axis) {
            auto coordinate = [axis](Vec2 q) { return axis == 0 ? q.x : q.y; };
            double lo = 0, hi = 1;
            const bool increasing = coordinate(original.end) > coordinate(original.start);
            for (unsigned i = 0; i < 60; ++i) {
                const double mid = lo + (hi - lo) * 0.5;
                const double v = coordinate(original.point(mid));
                if ((v < coordinate(p)) == increasing) lo = mid;
                else hi = mid;
            }
            const auto q = original.point(lo + (hi - lo) * 0.5);
            best = std::min(best, std::max(std::abs(p.x - q.x), std::abs(p.y - q.y)));
        }
        start = segment.end;
    }
    return best;
}
std::array<ShapeCubic, 4> circle_cubics() {
    std::array<ShapeCubic, 4> result{};
    Vec2 p{0, -1};
    for (std::size_t i = 0; i < circle.size(); ++i) {
        result[i] = {p, circle[i].control1, circle[i].control2, circle[i].end};
        p = circle[i].end;
    }
    return result;
}
}

static UTest cases{"hanim.shape", [] {
    "point paths preserve endpoints and express the same bend in any chord frame"_test = [] {
        const auto path = PointPath::bend(.25);
        expect(path.valid() && !path.linear() && PointPath{}.linear());
        expect(close(path.interpolate({0, 0}, {8, 0}, .5), {4, 2}));
        expect(close(path.interpolate({3, 7}, {3, 15}, .5), {1, 11}));
        expect(close(path.interpolate({0, 0}, {16, 0}, .5), {8, 4}));
        for (double t : {0., .2, .5, .9, 1.}) expect(path.interpolate({2, 3}, {2, 3}, t) == Vec2{2, 3});
        expect(path.interpolate({1, 2}, {9, 2}, 0) == Vec2{1, 2});
        expect(path.interpolate({1, 2}, {9, 2}, 1) == Vec2{9, 2});
        expect(path.interpolate({1, 2}, {9, 2}, 1.5) == Vec2{13, 2}) << "extrapolated baseline has no process displacement";
        const auto combined = PointPath::bend(.125).added(PointPath::bend(.125));
        expect(combined.interpolate({0, 0}, {8, 0}, .5) == path.interpolate({0, 0}, {8, 0}, .5));
        const PointPath asymmetric{{0, 1}, {0, -1}};
        expect(asymmetric.interpolate({0, 0}, {8, 0}, .25).y > 0);
        expect(asymmetric.interpolate({0, 0}, {8, 0}, .75).y < 0);
    };
    "process path changes matched vertex trajectories without changing correspondence or endpoints"_test = [] {
        const auto plain = PreparedShapeMorph::prepare(tri(), disk());
        ShapeMorphOptions options; options.point_path = PointPath::bend(.35);
        const auto curved = PreparedShapeMorph::prepare(tri(), disk(), options);
        expect(plain && curved); if (!plain || !curved) return;
        expect(eq(plain->segment_count(), curved->segment_count()));
        expect(plain->target_reversed() == curved->target_reversed());
        expect(plain->target_start_fraction() == curved->target_start_fraction());
        for (double t : {0., 1., -1., 2.}) {
            const auto a = sample(*plain, t), b = sample(*curved, t);
            expect(std::ranges::equal(a, b, same));
        }
        const auto a = sample(*plain, .37), b = sample(*curved, .37);
        expect(!std::ranges::equal(a, b, same)); connected(b);
        std::vector<ShapeCubic> output(curved->segment_count());
        const auto before = allocations.load(); bool valid = true;
        for (unsigned i = 0; i < 1000; ++i) {
            const double t = static_cast<double>((i * 37) % 1001) / 1000;
            valid = valid && curved->sample(t, output).has_value();
            for (std::size_t j = output.size(); j > 0; --j) {
                const auto part = curved->sample_segment(t, j - 1);
                valid = valid && part.has_value() && same(*part, output[j - 1]);
            }
        }
        const auto after = allocations.load(); expect(valid); expect(eq(before, after));
        expect(std::ranges::equal(b, sample(*curved, .37), same));
        for (double value : {std::numeric_limits<double>::quiet_NaN(), std::numeric_limits<double>::infinity(), 1e7}) {
            options.point_path.control2.x = value;
            const auto bad = PreparedShapeMorph::prepare(tri(), disk(), options);
            expect(!bad && bad.error() == ShapeMorphError::invalid_options);
        }
    };
    "triangle to circle is one moving cubic contour with original endpoint geometry"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(tri(), disk());
        expect(prepared.has_value());
        if (!prepared) return;
        const auto a = sample(*prepared, 0), b = sample(*prepared, 1), middle = sample(*prepared, 0.5);
        expect(prepared->segment_count() >= 4);
        connected(a); connected(b); connected(middle);
        bool moved = false;
        for (std::size_t i = 0; i < middle.size(); ++i) {
            expect(close(middle[i].control1, {(a[i].control1.x + b[i].control1.x) * 0.5,
                                             (a[i].control1.y + b[i].control1.y) * 0.5}));
            moved = moved || (!same(middle[i], a[i]) && !same(middle[i], b[i]));
            for (double t : {0.0, 0.2, 0.5, 0.8, 1.0}) {
                const auto p = a[i].point(t);
                const double left = std::abs(p.y + 2 * p.x + 1);
                const double right = std::abs(p.y - 2 * p.x + 1);
                expect(std::min({left, right, std::abs(p.y - 1)}) < 1e-10) << "triangle sides stay exact straight lines";
                expect(circle_locus_error(b[i].point(t)) < 1e-10) << "target retains original Bezier locus, not sampled chords";
            }
        }
        expect(moved) << "intermediate controls differ from both endpoints; no pair of faded fixed shapes";
        for (Vec2 corner : {Vec2{0, -1}, Vec2{-1, 1}, Vec2{1, 1}}) {
            bool retained = false;
            for (const auto& c : a) retained = retained || close(c.start, corner);
            expect(retained) << "original sharp vertex is a subdivision boundary";
        }
    };

    "quadratic degree elevation and subdivision preserve every original curved endpoint"_test = [] {
        const std::array<ShapeSegment, 2> lens{{ShapeSegment::quadratic({2, -2}, {4, 0}), ShapeSegment::quadratic({2, 2}, {0, 0})}};
        const auto prepared = PreparedShapeMorph::prepare({{0, 0}, lens}, disk(), {.align_start = false});
        expect(prepared.has_value());
        if (!prepared) return;
        const auto result = sample(*prepared, 0);
        const auto quadratic = [](double t, bool bottom) {
            return Vec2{4 * t, (bottom ? 4 : -4) * t * (1 - t)};
        };
        for (const auto& c : result) for (double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
            const auto p = c.point(t);
            const auto expected = quadratic(p.x / 4, p.y >= 0);
            expect(close(p, expected)) << "endpoint is the exact quadratic locus, not a polyline";
        }
        expect(nearest({2, -1}, result) < 0.01 && nearest({2, 1}, result) < 0.01) << "both arcs survive";
    };

    "cubic controls remain exact when no subdivision is needed"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(disk(), disk(), {.align_start = false});
        expect(prepared.has_value());
        if (!prepared) return;
        const auto result = sample(*prepared, 0);
        const auto originals = circle_cubics();
        expect(eq(result.size(), originals.size()));
        for (std::size_t i = 0; i < result.size(); ++i) expect(same(result[i], originals[i]));
    };

    "opposite winding and shifted start align without rotating the shape"_test = [] {
        const std::array<ShapeSegment, 3> a{{ShapeSegment::line({1, -1}), ShapeSegment::line({1, 1}), ShapeSegment::line({-1, 1})}};
        const std::array<ShapeSegment, 3> b{{ShapeSegment::line({1, -1}), ShapeSegment::line({-1, -1}), ShapeSegment::line({-1, 1})}};
        const auto prepared = PreparedShapeMorph::prepare({{-1, -1}, a}, {{1, 1}, b});
        expect(prepared.has_value());
        if (!prepared) return;
        expect(prepared->target_reversed());
        expect(prepared->target_start_fraction() > 0);
        const auto first = sample(*prepared, 0), last = sample(*prepared, 1), mid = sample(*prepared, 0.5);
        for (std::size_t i = 0; i < first.size(); ++i) {
            expect(close(first[i].start, last[i].start));
            expect(close(first[i].control1, last[i].control1));
            expect(close(first[i].control2, last[i].control2));
            expect(close(first[i].end, last[i].end));
            expect(close(first[i].start, mid[i].start)) << "identical squares do not collapse due to phase or winding";
        }
    };

    "alignment can be disabled and preserves explicit traversal"_test = [] {
        const std::array<ShapeSegment, 2> backwards{{ShapeSegment::line({1, 1}), ShapeSegment::line({-1, 1})}};
        const auto prepared = PreparedShapeMorph::prepare(tri(), {{0, -1}, backwards}, {.align_direction = false, .align_start = false});
        expect(prepared.has_value());
        if (!prepared) return;
        expect(!prepared->target_reversed());
        expect(eq(std::bit_cast<std::uint64_t>(double(prepared->target_start_fraction())), std::bit_cast<std::uint64_t>(double(0.0))));
        const auto a = sample(*prepared, 0), b = sample(*prepared, 1);
        expect(a.front().control1.x < 0 && b.front().control1.x > 0);
    };

    "concave star to curved contour keeps all ten protected source corners"_test = [] {
        std::array<Vec2, 10> vertices{};
        for (std::size_t i = 0; i < vertices.size(); ++i) {
            const double angle = static_cast<double>(i) * dm::pi / 5;
            const double radius = i % 2 ? 0.45 : 1.0;
            vertices[i] = {radius * dm::sin(angle), -radius * dm::cos(angle)};
        }
        std::array<ShapeSegment, 9> star{};
        for (std::size_t i = 0; i < star.size(); ++i) star[i] = ShapeSegment::line(vertices[i + 1]);
        const auto prepared = PreparedShapeMorph::prepare({vertices[0], star}, disk());
        expect(prepared.has_value());
        if (!prepared) return;
        const auto result = sample(*prepared, 0);
        for (auto vertex : vertices) {
            bool retained = false;
            for (const auto& c : result) retained = retained || close(c.start, vertex);
            expect(retained);
        }
        connected(sample(*prepared, 0.37));
    };

    "arbitrary seek, reverse sampling and a re-prepared intermediate are continuous"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(tri(), disk());
        expect(prepared.has_value());
        if (!prepared) return;
        const auto forward = sample(*prepared, 0.37);
        for (double t : {1.0, 0.9, 0.1, 0.0, 0.8}) (void)sample(*prepared, t);
        const auto again = sample(*prepared, 0.37);
        for (std::size_t i = 0; i < forward.size(); ++i) expect(same(forward[i], again[i])) << "seek order cannot mutate the plan";
        std::vector<ShapeSegment> segments;
        for (const auto& c : forward) segments.push_back(ShapeSegment::cubic(c.control1, c.control2, c.end));
        const auto retarget = PreparedShapeMorph::prepare({forward.front().start, segments}, tri(), {.align_start = false});
        expect(retarget.has_value());
        if (!retarget) return;
        const auto restart = sample(*retarget, 0);
        for (const auto& c : restart) for (double t : {0.0, 0.5, 1.0})
            expect(nearest(c.point(t), forward) < 0.004) << "retarget starts on sampled geometry";
        // Geometry continuity only: this primitive does not promise velocity continuity.
        const auto low = sample(*prepared, -1), high = sample(*prepared, 2);
        const auto first = sample(*prepared, 0), last = sample(*prepared, 1);
        for (std::size_t i = 0; i < low.size(); ++i) { expect(same(low[i], first[i])); expect(same(high[i], last[i])); }
    };

    "open, empty, degenerate and invalid commands return explicit errors"_test = [] {
        expect(PreparedShapeMorph::prepare({{0, 0}, {}}, disk()).error() == ShapeMorphError::empty_contour);
        expect(PreparedShapeMorph::prepare({{0, -1}, triangle, false}, disk()).error() == ShapeMorphError::open_contour);
        const std::array<ShapeSegment, 1> point{{ShapeSegment::line({0, 0})}};
        expect(PreparedShapeMorph::prepare({{0, 0}, point}, disk()).error() == ShapeMorphError::degenerate_contour);
        const std::array<ShapeSegment, 2> line{{ShapeSegment::line({1, 1}), ShapeSegment::line({2, 2})}};
        expect(PreparedShapeMorph::prepare({{0, 0}, line}, disk()).error() == ShapeMorphError::degenerate_contour);
        auto invalid = triangle;
        invalid[0].verb = static_cast<ShapeVerb>(99);
        expect(PreparedShapeMorph::prepare({{0, -1}, invalid}, disk()).error() == ShapeMorphError::invalid_verb);
        expect(eq(describe(ShapeMorphError::open_contour).name, std::string_view("hanim.shape.open-contour")));
    };

    "nonfinite coordinates, unsafe numeric range and invalid option budgets fail preparation"_test = [] {
        auto invalid = circle;
        invalid[0].control2.x = std::numeric_limits<double>::infinity();
        expect(PreparedShapeMorph::prepare(tri(), {{0, -1}, invalid}).error() == ShapeMorphError::nonfinite_coordinate);
        invalid = circle;
        invalid[0].control1.y = std::numeric_limits<double>::quiet_NaN();
        expect(PreparedShapeMorph::prepare(tri(), {{0, -1}, invalid}).error() == ShapeMorphError::nonfinite_coordinate);
        expect(PreparedShapeMorph::prepare({{1e200, 0}, triangle}, disk()).error() == ShapeMorphError::numerical_range);
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.max_input_segments = 0}).error() == ShapeMorphError::invalid_options);
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.arc_samples = 257}).error() == ShapeMorphError::invalid_options);
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.alignment_samples = 3}).error() == ShapeMorphError::invalid_options);
    };

    "implicit close and correspondence subdivisions count against segment budgets"_test = [] {
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.max_input_segments = 2}).error() == ShapeMorphError::segment_budget);
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.max_output_segments = 3}).error() == ShapeMorphError::segment_budget);
        auto exact = PreparedShapeMorph::prepare(tri(), disk());
        expect(exact.has_value());
        if (!exact) return;
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.max_output_segments = exact->segment_count()}).has_value());
        expect(PreparedShapeMorph::prepare(tri(), disk(), {.max_output_segments = exact->segment_count() - 1}).error() == ShapeMorphError::segment_budget);
    };

    "invalid seek and undersized buffers fail atomically"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(tri(), disk());
        expect(prepared.has_value());
        if (!prepared) return;
        const ShapeCubic sentinel{{7, 8}, {9, 10}, {11, 12}, {13, 14}};
        std::vector<ShapeCubic> output(prepared->segment_count() + 1, sentinel);
        expect(prepared->sample(0.5, std::span(output).first(prepared->segment_count() - 1)).error() == ShapeMorphError::output_too_small);
        expect(prepared->sample(std::numeric_limits<double>::quiet_NaN(), output).error() == ShapeMorphError::invalid_progress);
        expect(prepared->sample(std::numeric_limits<double>::infinity(), output).error() == ShapeMorphError::invalid_progress);
        for (const auto& c : output) expect(same(c, sentinel));
        expect(prepared->sample(0.5, output).has_value());
        expect(same(output.back(), sentinel)) << "caller storage beyond the written span stays intact";
        PreparedShapeMorph empty;
        expect(empty.sample(0.5, output).error() == ShapeMorphError::unprepared);
    };

    "uniform tiny and large scales retain geometry without squared-length underflow"_test = [] {
        for (double scale : {1e-200, 1e90}) {
            auto source = triangle;
            auto target = circle;
            for (auto* segments : {static_cast<ShapeSegment*>(source.data()), target.data()}) {
                const auto count = segments == source.data() ? source.size() : target.size();
                for (std::size_t i = 0; i < count; ++i) {
                    for (auto* p : {&segments[i].end, &segments[i].control1, &segments[i].control2}) {
                        p->x *= scale; p->y *= scale;
                    }
                }
            }
            const auto prepared = PreparedShapeMorph::prepare({{0, -scale}, source}, {{0, -scale}, target});
            expect(prepared.has_value());
            if (!prepared) continue;
            const auto result = sample(*prepared, 1);
            connected(result);
            for (const auto& cubic : result) for (double t : {0.0, 0.3, 0.7, 1.0}) {
                const auto point = cubic.point(t);
                expect(circle_locus_error({point.x / scale, point.y / scale}) < 1e-10) << "shape is invariant under a finite uniform scale";
            }
        }
    };

    "a positive edge below perimeter precision is rejected rather than silently removed"_test = [] {
        const std::array<ShapeSegment, 4> tiny_edge{{
            ShapeSegment::line({1, 0}), ShapeSegment::line({1, 1e-20}),
            ShapeSegment::line({1, 1}), ShapeSegment::line({0, 1})}};
        const auto result = PreparedShapeMorph::prepare({{0, 0}, tiny_edge}, disk());
        expect(!result.has_value());
        if (!result) expect(result.error() == ShapeMorphError::numerical_range);
    };

    "prepared contour samples have a cross-toolchain conformance fingerprint"_test = [] {
        const auto fingerprint = [](std::initializer_list<ShapeMorphOptions> each) {
        Hash digest;
        for (const auto& options : each) {
            const auto prepared = PreparedShapeMorph::prepare(tri(), disk(), options);
            expect(fatal(prepared.has_value()));
            digest.u64(prepared->segment_count());
            digest.f64(prepared->target_start_fraction());
            std::vector<ShapeCubic> output(prepared->segment_count());
            for (unsigned i = 0; i <= 64; ++i) {
                expect(prepared->sample(static_cast<double>(i) / 64, output).has_value());
                for (const auto& c : output)
                    for (auto p : {c.start, c.control1, c.control2, c.end}) { digest.f64(p.x); digest.f64(p.y); }
            }
        }
        return digest.hex();
        };
        // By even shares of the lengths, and by features (the default).
        expect(eq(fingerprint({ShapeMorphOptions{.pair_features = false}, ShapeMorphOptions{.align_direction = false, .align_start = false}}), std::string("37b21beebb9bc81e")));
        expect(eq(fingerprint({ShapeMorphOptions{}}), std::string("f5a15c5522618bb7")));
    };

    "streaming segment samples equal bulk output in arbitrary order without allocating"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(tri(), disk());
        expect(prepared.has_value());
        if (!prepared) return;
        for (double t : {1.0, 0.37, 0.0, -1.0, 2.0}) {
            const auto bulk = sample(*prepared, t);
            bool equal = true;
            const auto before = allocations.load(std::memory_order_relaxed);
            for (std::size_t i = bulk.size(); i > 0; --i) {
                const auto streamed = prepared->sample_segment(t, i - 1);
                equal = equal && streamed.has_value() && same(*streamed, bulk[i - 1]);
            }
            const auto after = allocations.load(std::memory_order_relaxed);
            expect(equal); expect(eq(after, before));
        }
        const auto invalid = prepared->sample_segment(0.5, prepared->segment_count());
        expect(!invalid && invalid.error() == ShapeMorphError::invalid_segment);
        const auto nonfinite = prepared->sample_segment(std::numeric_limits<double>::infinity(), 0);
        expect(!nonfinite && nonfinite.error() == ShapeMorphError::invalid_progress);
        const auto empty = PreparedShapeMorph{}.sample_segment(0.5, 0);
        expect(!empty && empty.error() == ShapeMorphError::unprepared);
    };

    "warm sampling performs no scalar or array allocation and has immutable storage"_test = [] {
        const auto prepared = PreparedShapeMorph::prepare(tri(), disk());
        expect(prepared.has_value());
        if (!prepared) return;
        std::vector<ShapeCubic> output(prepared->segment_count());
        const auto* storage = output.data();
        const auto probe_before = allocations.load(std::memory_order_relaxed);
        auto* scalar_probe = ::operator new(1);
        auto* array_probe = ::operator new[](1);
        ::operator delete(scalar_probe); ::operator delete[](array_probe);
        expect(eq(allocations.load(std::memory_order_relaxed) - probe_before, std::size_t{2}));
        const auto before = allocations.load(std::memory_order_relaxed);
        bool all_ok = true;
        for (unsigned i = 0; i < 10000; ++i)
            all_ok = all_ok && prepared->sample(static_cast<double>((i * 37) % 1001) / 1000, output).has_value();
        const auto after = allocations.load(std::memory_order_relaxed);
        expect(all_ok);
        expect(eq(after, before));
        expect(output.data() == storage);
    };

    "strokes: two open paths morph end to end (turned round when their ends lie the other way), never closed; a stroke never into an outline; strokes pair with strokes"_test = [] {
        // A hook and a straight stroke, both open.
        const std::array hook{ShapeSegment::line({0, 10}), ShapeSegment::cubic({0, 14}, {4, 16}, {8, 14})};
        const std::array straight{ShapeSegment::line({20, 0})}, leftward{ShapeSegment::line({0, 10})};
        const ShapeContour a{{0, 0}, hook, false}, b{{20, 10}, leftward, false};  // b runs right to left: its end is near a's start
        auto morph = PreparedShapeMorph::prepare(a, b);
        expect(morph.has_value()) << (morph ? "" : "refused");
        if (!morph) return;
        expect(!morph->closed() && morph->target_reversed()) << "open, the target turned round";
        std::vector<ShapeCubic> out(morph->segment_count());
        for (const double t : {0.0, 0.5, 1.0}) {
            expect(morph->sample(t, out).has_value());
            expect(!(out.back().end == out.front().start)) << std::format("at {}: its two ends apart, not closed", t);
        }
        expect(morph->sample(0, out).has_value() && out.front().start == Vec2{0, 0} && out.back().end == Vec2{8, 14}) << "it starts as the hook";
        expect(morph->sample(1, out).has_value() && out.front().start == Vec2{0, 10} && out.back().end == Vec2{20, 10}) << "and ends as the stroke, turned round";
        expect(PreparedShapeMorph::prepare(a, disk()).error() == ShapeMorphError::open_contour) << "a stroke into an outline: refused";
        // An object of an outline and two strokes, into one of the same: strokes pair with strokes, the outline with the outline.
        const std::array from{disk(), a, ShapeContour{{30, 0}, straight, false}};
        const std::array to{ShapeContour{{0, -1}, circle}, ShapeContour{{30, 1}, straight, false}, ShapeContour{{0, 1}, hook, false}};
        const auto pairs = pair_contours(from, to);
        expect(pairs.has_value()) << "paired";
        if (!pairs) return;
        const auto to_of = [&](std::size_t from_index) {
            for (const auto& pair : *pairs) if (pair.from == from_index) return pair.to;
            return ContourPair::none;
        };
        expect(to_of(0) == 0 && to_of(1) == 2 && to_of(2) == 1) << std::format("the disk with the circle, each stroke with its nearest stroke: {} {} {}", to_of(0), to_of(1), to_of(2));
    };
    "a limb and the same limb heavy are a pair, however much more ink it has: an A of a hairline and one of a slab, its bar with its bar"_test = [] {
        // As a variable font has it: a roof, and a bar laid across it, each a contour of its own.
        const auto lines = [](std::initializer_list<Vec2> points) {
            std::vector<ShapeSegment> out;
            for (const Vec2 at : points) out.push_back(ShapeSegment::line(at));
            return out;
        };
        const auto roof = lines({{-2.4, -56}, {2.4, -56}, {44.6, 56}, {40.9, 56}, {0, -52}, {-40.9, 56}});
        const auto bar = lines({{-28, 15.3}, {28, 15.3}, {28, 18.8}});
        const auto slab = lines({{-18.5, -56}, {17.3, -56}, {56, 56}, {26, 56}, {-0.5, -28}, {-26, 56}});
        const auto beam = lines({{-30.5, 12}, {30.5, 12}, {30.5, 32.3}});
        const std::array thin{ShapeContour{{-44.6, 56}, roof}, ShapeContour{{-28, 18.8}, bar}};
        for (const bool other : {false, true}) {
            const ShapeContour whole{{-56, 56}, slab}, across{{-30.5, 32.3}, beam};
            const std::array heavy{other ? across : whole, other ? whole : across};
            for (const bool back : {false, true}) {
                const auto pairs = back ? pair_contours(heavy, thin) : pair_contours(thin, heavy);
                expect(fatal(pairs.has_value() && pairs->size() == 2u));
                for (const auto& pair : *pairs) expect(eq(back ? pair.from : pair.to, other ? 1 - (back ? pair.to : pair.from) : (back ? pair.to : pair.from))) << other << back;
            }
        }
    };

    "a turn (D-360): a part turned about a point keeps its distance to it all the way; grown, the distance grows geometrically; the ends exact"_test = [] {
        const double angle = 100 * std::numbers::pi / 180;
        const Vec2 centre{5, 3};
        const auto turned = [&](Vec2 p, double by, double size = 1) {
            const double c = std::cos(by), s = std::sin(by);
            return Vec2{centre.x + size * (c * (p.x - centre.x) - s * (p.y - centre.y)), centre.y + size * (s * (p.x - centre.x) + c * (p.y - centre.y))};
        };
        const std::vector<Vec2> from{{0, -1}, {-1, 1}, {1, 1}, {0.5, 2}};
        std::vector<Vec2> to;
        for (const Vec2 p : from) to.push_back(turned(p, angle));
        const Turn turn = Turn::fit(from, to);
        expect(std::abs(turn.angle - angle) < 1e-12 && std::abs(turn.log_scale) < 1e-12) << turn.angle << " " << turn.log_scale;
        const auto fixed = turn.centre();
        expect(fixed.has_value() && close(*fixed, centre, 1e-9));
        double worst = 0, straight_least = 1e9;
        for (int step = 0; step <= 16; ++step) {
            const auto frame = turn.frame(step / 16.0);
            for (std::size_t index = 0; index < from.size(); ++index) {
                const Vec2 at = frame.interpolate(from[index], to[index]);
                const double radius = std::hypot(from[index].x - centre.x, from[index].y - centre.y);
                worst = std::max(worst, std::abs(std::hypot(at.x - centre.x, at.y - centre.y) - radius));
                const Vec2 line = lerp(from[index], to[index], step / 16.0);
                straight_least = std::min(straight_least, std::hypot(line.x - centre.x, line.y - centre.y) / radius);
                if (step == 0) expect(at == from[index]);
                if (step == 16) expect(at == to[index]) << "the ends exactly";
            }
        }
        expect(worst < 1e-9) << worst;
        expect(straight_least < 0.7) << "a straight line cuts the corner: " << straight_least;  // cos 50°
        // Turned and grown 1.5 times: the distance is 1.5^t times as far, the angle t of the way.
        std::vector<Vec2> grown;
        for (const Vec2 p : from) grown.push_back(turned(p, angle, 1.5));
        const Turn spiral = Turn::fit(from, grown);
        for (int step = 0; step <= 8; ++step) {
            const double t = step / 8.0;
            const Vec2 at = spiral.frame(t).interpolate(from[0], grown[0]);
            const double expected = std::pow(1.5, t) * std::hypot(from[0].x - centre.x, from[0].y - centre.y);
            expect(std::abs(std::hypot(at.x - centre.x, at.y - centre.y) - expected) < 1e-9) << t;
            expect(close(at, turned(from[0], angle * t, std::pow(1.5, t)), 1e-9)) << t;
        }
    };

    "a turn: nothing turning is a straight shift; whole turns more spin about the pivot; a shape morph samples along one"_test = [] {
        const std::vector<Vec2> from{{0, 0}, {2, 0}, {2, 1}}, to{{3, 4}, {5, 4}, {5, 5}};
        const Turn shift = Turn::fit(from, to);
        expect(shift.shift_only() && !shift.centre().has_value());
        for (int step = 0; step <= 4; ++step)
            for (std::size_t index = 0; index < from.size(); ++index)
                expect(close(shift.frame(step / 4.0).interpolate(from[index], to[index]), lerp(from[index], to[index], step / 4.0), 1e-12));
        // A whole turn more: the pivot follows the same way, the part spins about it once besides.
        const Turn once = Turn::fit(from, to, 1);
        const Vec2 pivot = Turn::fit(from, to).frame(0.5).interpolate(once.pivot, {once.pivot.x + once.shift.x, once.pivot.y + once.shift.y});
        const Vec2 half = once.frame(0.5).interpolate(from[1], to[1]);
        expect(close(half, {2 * pivot.x - (from[1].x + 1.5), 2 * pivot.y - (from[1].y + 2)}, 1e-9)) << half.x << " " << half.y;
        // A triangle turned a quarter about the origin: sampled along the turn, every point keeps its radius.
        std::array<ShapeSegment, 2> quarter{{ShapeSegment::line({-1, -1}), ShapeSegment::line({-1, 1})}};
        const auto plan = PreparedShapeMorph::prepare(tri(), {{1, 0}, quarter}, {.align_direction = false, .align_start = false});
        expect(plan.has_value());
        if (!plan) return;
        std::vector<Vec2> ends_from, ends_to;
        for (const auto& cubic : plan->from_cubics()) ends_from.insert(ends_from.end(), {cubic.start, cubic.control1, cubic.control2});
        for (const auto& cubic : plan->to_cubics()) ends_to.insert(ends_to.end(), {cubic.start, cubic.control1, cubic.control2});
        const Turn quarter_turn = Turn::fit(ends_from, ends_to);
        expect(std::abs(quarter_turn.angle - std::numbers::pi / 2) < 1e-9) << quarter_turn.angle;
        std::vector<ShapeCubic> out(plan->segment_count());
        expect(plan->sample(quarter_turn.frame(0.5), out).has_value());
        for (std::size_t index = 0; index < out.size(); ++index) {
            const auto& a = plan->from_cubics()[index];
            expect(std::abs(std::hypot(out[index].start.x, out[index].start.y) - std::hypot(a.start.x, a.start.y)) < 1e-9) << index;
        }
        expect(plan->sample(quarter_turn.frame(1), out).has_value());
        for (std::size_t index = 0; index < out.size(); ++index) expect(out[index].end == plan->to_cubics()[index].end);
    };

    "a turn: the same bits on every platform (pinned)"_test = [] {
        const std::vector<Vec2> from{{0.3, -1.2}, {0.8, 0.5}, {-1.1, 0.4}}, to{{2.2, 1.7}, {1.9, 3.1}, {0.4, 2.6}};
        const auto frame = Turn::fit(from, to, -1).frame(0.37);
        std::uint64_t mixed = 0;
        for (std::size_t index = 0; index < from.size(); ++index) {
            const Vec2 at = frame.interpolate(from[index], to[index]);
            mixed = mixed * 1000003u ^ std::bit_cast<std::uint64_t>(at.x);
            mixed = mixed * 1000003u ^ std::bit_cast<std::uint64_t>(at.y);
        }
        expect(mixed == 0xe553e91666ebc58dull) << std::format("{:016x}", mixed);  // pinned with GCC 16 on x86-64
    };
    "polygons whose corners differ in their last bits all have their morph: a start a hair from a corner is that corner"_test = [] {
        // Corners as a platform's own cosine rounds them (the last place either way): macOS' refused one of two thousand.
        const auto polygon = [](int corners, double radius, double turn, std::uint64_t& seed, Vec2& start) {
            std::vector<ShapeSegment> edges;
            const auto nudged = [&](double value) {
                seed = seed * 6364136223846793005ull + 1442695040888963407ull;
                const auto way = (seed >> 60) % 3;
                return way == 0 ? value : std::nextafter(value, way == 1 ? 1e9 : -1e9);
            };
            for (int corner = 0; corner < corners; ++corner) {
                const double angle = turn + 2 * std::numbers::pi * corner / corners;
                const Vec2 at{nudged(radius * std::cos(angle)), nudged(radius * std::sin(angle))};
                if (corner == 0) start = at;
                else edges.push_back(ShapeSegment::line(at));
            }
            return edges;
        };
        std::map<ShapeMorphError, int> refused;
        std::uint64_t seed = 1;
        for (int round = 0; round < 8; ++round)
            for (int index = 0; index < 2000; ++index) {
                Vec2 from_start{}, to_start{};
                const auto from = polygon(3 + index % 5, 20 + index % 13, 0.1 * index, seed, from_start);
                const auto to = polygon(4 + index % 7, 30 + index % 11, -0.07 * index, seed, to_start);
                const auto plan = PreparedShapeMorph::prepare({from_start, from}, {to_start, to}, {});
                if (!plan) ++refused[plan.error()];
            }
        expect(refused.empty()) << (refused.empty() ? std::string{} : std::format("{} of 16000 refused: {}", refused.begin()->second, describe(refused.begin()->first).name));
    };

    "contours of one make: segment for segment, corners to corners, nothing cut; of different make, or turned the other way, as before"_test = [] {
        // An H, thin and heavy: the same twelve lines.
        const auto letter = [](double stem, double bar) {
            const double w = 10, h = 14;
            return std::array<ShapeSegment, 12>{ShapeSegment::line({stem, 0}), ShapeSegment::line({stem, (h - bar) / 2}), ShapeSegment::line({w - stem, (h - bar) / 2}), ShapeSegment::line({w - stem, 0}),
                                                ShapeSegment::line({w, 0}), ShapeSegment::line({w, h}), ShapeSegment::line({w - stem, h}), ShapeSegment::line({w - stem, (h + bar) / 2}),
                                                ShapeSegment::line({stem, (h + bar) / 2}), ShapeSegment::line({stem, h}), ShapeSegment::line({0, h}), ShapeSegment::line({0, 0})};
        };
        const auto thin = letter(0.6, 0.6), heavy = letter(3.4, 3), middle = letter(2, 1.8);
        const auto plan = PreparedShapeMorph::prepare({{0, 0}, thin}, {{0, 0}, heavy});
        expect(fatal(plan.has_value()));
        expect(eq(plan->segment_count(), std::size_t{12}));
        const auto half = sample(*plan, 0.5);
        for (std::size_t index = 0; index < half.size(); ++index) expect(close(half[index].end, middle[index].end)) << index;
        expect(PreparedShapeMorph::prepare(tri(), disk())->segment_count() > 4u) << "of different make: cut where either has a corner";
        // The same corners from another start: found by where it lies, as before.
        auto turned = heavy;
        std::ranges::rotate(turned, turned.begin() + 6);
        const auto found = PreparedShapeMorph::prepare({{0, 0}, thin}, {turned.back().end, turned});
        expect(fatal(found.has_value()));
        const auto end = sample(*found, 1);
        expect(std::ranges::any_of(end, [](const ShapeCubic& cubic) { return close(cubic.end, {0, 0}, 1e-9); }) && close(sample(*found, 0).front().start, {0, 0}, 1e-9));
    };
}};
