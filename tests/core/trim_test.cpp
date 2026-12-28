// Trim paths (HA5): the part of a path between two fractions of its length, as exact curves — sampled over a whole
// course (ends, several middles), across the point a closed contour begins, over several contours, and interrupted.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

namespace {

constexpr double k = 0.5522847498307936;
constexpr std::array<ShapeSegment, 4> circle{{
    ShapeSegment::cubic({k, -1}, {1, -k}, {1, 0}),
    ShapeSegment::cubic({1, k}, {k, 1}, {0, 1}),
    ShapeSegment::cubic({-k, 1}, {-1, k}, {-1, 0}),
    ShapeSegment::cubic({-1, -k}, {-k, -1}, {0, -1}),
}};
constexpr std::array<ShapeSegment, 1> ten{{ShapeSegment::line({10, 0})}};
constexpr std::array<ShapeSegment, 1> quarter{{ShapeSegment::quadratic({5, 5}, {10, 0})}};

ShapeContour ring() { return {{0, -1}, circle, true}; }
ShapeContour bar(bool closed = false) { return {{0, 0}, ten, closed}; }

double total(const std::vector<PathContour>& parts) {
    double sum = 0;
    for (const PathContour& c : parts) sum += arc_length(c.view());
    return sum;
}
Vec2 last_point(const PathContour& c) { return c.segments.empty() ? c.start : c.segments.back().end; }
bool near(Vec2 a, Vec2 b, double eps) { return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps; }

}  // namespace

static UTest cases{"hanim.trim", [] {
    "a line trimmed: the stretch between the fractions, its ends where the length says"_test = [] {
        const std::array<ShapeContour, 1> path{bar()};
        const auto parts = trim_contours(path, {.start = 0.25, .end = 0.75});
        expect(parts.size() == 1u && !parts[0].closed);
        if (parts.size() != 1) return;
        expect(near(parts[0].start, {2.5, 0}, 1e-12) && near(last_point(parts[0]), {7.5, 0}, 1e-12));
        expect(std::abs(total(parts) - 5.0) < 1e-12);
        const auto flipped = trim_contours(path, {.start = 0.75, .end = 0.25});
        expect(flipped.size() == 1u && near(flipped[0].start, {2.5, 0}, 1e-12)) << "end before start is the same part";
    };

    "a curve is cut as a curve: lengths and points on the circle, the cubics kept"_test = [] {
        const std::array<ShapeContour, 1> path{ring()};
        const double whole = arc_length(path[0]);
        expect(std::abs(whole - 2 * std::numbers::pi) < 1e-3) << "four cubics make the circle to 3e-4";
        const auto half = trim_contours(path, {.start = 0, .end = 0.5});
        expect(half.size() == 1u);
        if (half.size() != 1) return;
        expect(std::abs(total(half) - whole / 2) < 1e-9 * whole);
        for (const ShapeSegment& s : half[0].segments) expect(s.verb == ShapeVerb::cubic);
        expect(near(half[0].start, {0, -1}, 1e-12) && near(last_point(half[0]), {0, 1}, 1e-12)) << "half the turn from the top is the bottom";
        // A cut in the middle of a cubic: still on the (cubic) circle within its own error.
        const auto part = trim_contours(path, {.start = 0.1, .end = 0.35});
        expect(part.size() == 1u);
        if (part.size() != 1) return;
        for (const Vec2 p : {part[0].start, last_point(part[0])}) expect(std::abs(std::hypot(p.x, p.y) - 1) < 3e-4);
        expect(std::abs(total(part) - 0.25 * whole) < 1e-9 * whole);
    };

    "a quadratic is cut too, and its length is the curve's"_test = [] {
        const std::array<ShapeContour, 1> path{ShapeContour{{0, 0}, quarter, false}};
        const double length = arc_length(path[0]);
        // The parabola x = 10t, y = 10t(1 − t)·… the length of this arch is known by its speed: check by halves.
        const auto first = trim_contours(path, {.start = 0, .end = 0.5});
        const auto second = trim_contours(path, {.start = 0.5, .end = 1});
        expect(first.size() == 1u && second.size() == 1u);
        if (first.size() != 1 || second.size() != 1) return;
        expect(std::abs(total(first) - length / 2) < 1e-9 && std::abs(total(second) - length / 2) < 1e-9);
        expect(near(last_point(first[0]), second[0].start, 1e-12)) << "the halves meet";
        expect(first[0].segments[0].verb == ShapeVerb::quadratic);
    };

    "sampled over a whole reveal: nothing, then the length grows evenly, then the whole path as it was"_test = [] {
        const std::array<ShapeContour, 1> path{ring()};
        const double whole = arc_length(path[0]);
        Motion<std::array<double, 3>> reveal({0, 0, 0});
        reveal.tween_to(seconds{0}, {0, 1, 0}, seconds{1}, ease::linear);
        double before = -1;
        for (int i = 0; i <= 20; ++i) {
            const double t = i / 20.0;
            const auto parts = trim_contours(path, Trim::from_lanes(reveal.value(seconds{t})));
            const double drawn = total(parts);
            if (i == 0) expect(parts.empty()) << "nothing at the start";
            else expect(std::abs(drawn - t * whole) < 1e-8) << std::format("at {}: {} of {}", t, drawn, t * whole);
            expect(drawn >= before) << "it only grows";
            before = drawn;
            if (i == 20) {
                expect(parts.size() == 1u && parts[0].closed && parts[0].segments.size() == 4u) << "the end is the path itself, closed";
            }
        }
    };

    "the window carries across where a closed contour begins: one open contour; an open one's is two"_test = [] {
        const std::array<ShapeContour, 1> path{ring()};
        const double whole = arc_length(path[0]);
        const auto wrapped = trim_contours(path, {.start = 0, .end = 0.25, .offset = 0.9});
        expect(wrapped.size() == 1u && !wrapped[0].closed);
        if (wrapped.size() != 1) return;
        expect(std::abs(total(wrapped) - 0.25 * whole) < 1e-9);
        const auto at90 = trim_contours(path, {.start = 0, .end = 0.001, .offset = 0.9});
        expect(near(wrapped[0].start, at90[0].start, 1e-9)) << "begins at 0.9 of the length";
        const auto at15 = trim_contours(path, {.start = 0, .end = 0.15});
        expect(near(last_point(wrapped[0]), last_point(at15[0]), 1e-9)) << "ends at 0.15";
        const std::array<ShapeContour, 1> open{bar()};
        const auto two = trim_contours(open, {.start = 0, .end = 0.25, .offset = 0.9});
        expect(two.size() == 2u && std::abs(total(two) - 2.5) < 1e-12) << "an open path's window cannot join its ends";
    };

    "several contours: each by its own length, or all as one"_test = [] {
        constexpr std::array<ShapeSegment, 1> five{{ShapeSegment::line({20, 5})}};
        const std::array<ShapeContour, 2> paths{bar(), ShapeContour{{20, 0}, five, false}};  // 10 and 5 long
        const auto each = trim_contours(paths, {.start = 0, .end = 0.5});
        expect(each.size() == 2u && std::abs(total(each) - 7.5) < 1e-12) << "half of each";
        const auto chained = trim_contours(paths, {.start = 0, .end = 0.5, .contours = Trim::Contours::chained});
        expect(chained.size() == 1u && std::abs(total(chained) - 7.5) < 1e-12) << "half of the 15: all of the first, none of the second";
        expect(near(last_point(chained[0]), {7.5, 0}, 1e-12));
        const auto across = trim_contours(paths, {.start = 0.5, .end = 1, .contours = Trim::Contours::chained});
        expect(across.size() == 2u && near(across[0].start, {7.5, 0}, 1e-12) && std::abs(total(across) - 7.5) < 1e-12);
    };

    "interrupted: the reveal turned back mid-course carries on from where it was, and a seek gives the same drawing"_test = [] {
        const std::array<ShapeContour, 1> path{ring()};
        const double whole = arc_length(path[0]);
        Motion<std::array<double, 3>> reveal({0, 0, 0});
        reveal.tween_to(seconds{0}, {0, 1, 0}, seconds{1}, ease::linear);
        reveal.tween_to(seconds{0.4}, {0, 0, 0}, seconds{1}, ease::linear);  // hidden again, from 0.4 of the way
        const auto at = [&](double t) { return total(trim_contours(path, Trim::from_lanes(reveal.value(seconds{t})))); };
        expect(std::abs(at(0.4) - 0.4 * whole) < 1e-8) << "the turn begins where the reveal was";
        expect(std::abs(at(0.9) - 0.4 * (1 - 0.5) * whole) < 1e-8) << "halfway back";
        expect(at(1.5) == 0.0) << "gone";
        // Any order of seeking gives the same pictures.
        const double late = at(0.9), early = at(0.2);
        expect(at(0.9) == late && at(0.2) == early);
        expect(trim_contours(path, Trim::from_lanes(reveal.value(seconds{0.7}))).front().start == trim_contours(path, Trim::from_lanes(reveal.value(seconds{0.7}))).front().start);
    };

    "nothing visible and nothing valid: no contours"_test = [] {
        const std::array<ShapeContour, 1> path{bar()};
        expect(trim_contours(path, {.start = 0.5, .end = 0.5}).empty());
        expect(trim_contours(path, {.start = 0, .end = std::numeric_limits<double>::quiet_NaN()}).empty());
        expect(trim_contours({}, {}).empty());
        const auto whole = trim_contours(path, {.start = -2, .end = 3});
        expect(whole.size() == 1u && std::abs(total(whole) - 10) < 1e-12) << "wider than the path is the path";
    };
}};
