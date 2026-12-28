// Unlike shapes paired by their features (ShapeMorphOptions::pair_features): corners go to corners, a letter turning into
// another keeps an outline that does not cross itself, and alike shapes keep the plain correspondence.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace hanim;
using namespace mcpplibs::mtest;

namespace {

struct Outline {
    Vec2                      start{};
    std::vector<ShapeSegment> segments;
    [[nodiscard]] ShapeContour view() const { return {start, segments, true}; }
};
Outline polygon(std::initializer_list<Vec2> corners) {
    Outline out{.start = *corners.begin()};
    for (auto each = std::next(corners.begin()); each != corners.end(); ++each) out.segments.push_back(ShapeSegment::line(*each));
    return out;
}
// Drawn in units of a letter's height, y down.
const Outline capital = polygon({{0, 0}, {0.2, 0}, {0.2, 0.4}, {0.6, 0.4}, {0.6, 0}, {0.8, 0}, {0.8, 1}, {0.6, 1}, {0.6, 0.6}, {0.2, 0.6}, {0.2, 1}, {0, 1}});  // H
const Outline small = polygon({{0, 0}, {0.2, 0}, {0.2, 0.35}, {0.7, 0.35}, {0.75, 0.45}, {0.75, 1}, {0.55, 1}, {0.55, 0.55}, {0.2, 0.55}, {0.2, 1}, {0, 1}});         // h

std::vector<ShapeCubic> at(const PreparedShapeMorph& morph, double progress) {
    std::vector<ShapeCubic> out(morph.segment_count());
    expect(morph.sample(progress, out).has_value());
    return out;
}
double area(const std::vector<ShapeCubic>& curves) {
    double sum = 0;
    for (const ShapeCubic& one : curves) sum += one.start.x * one.end.y - one.end.x * one.start.y;
    return std::abs(sum) / 2;
}
// How many pairs of an outline's edges cross (its curves here are lines).
int crossings(const std::vector<ShapeCubic>& curves) {
    const auto side = [](Vec2 a, Vec2 b, Vec2 c) { return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x); };
    int        count = 0;
    for (std::size_t i = 0; i < curves.size(); ++i)
        for (std::size_t j = i + 2; j < curves.size(); ++j) {
            if (i == 0 && j + 1 == curves.size()) continue;
            const Vec2 a = curves[i].start, b = curves[i].end, c = curves[j].start, d = curves[j].end;
            count += side(a, b, c) * side(a, b, d) < -1e-12 && side(c, d, a) * side(c, d, b) < -1e-12;
        }
    return count;
}

}  // namespace

static UTest cases{"shape.pair", [] {
    "a letter into another: corners to corners, an outline that never crosses itself, its ink between the two"_test = [] {
        const auto paired = PreparedShapeMorph::prepare(capital.view(), small.view());
        const auto even = PreparedShapeMorph::prepare(capital.view(), small.view(), {.pair_features = false});
        expect(fatal(paired.has_value() && even.has_value()));
        int    crossed = 0, crossed_even = 0;
        double least = 1e9, least_even = 1e9;
        const double small_area = std::min(area(at(*paired, 0)), area(at(*paired, 1)));
        for (int step = 0; step <= 40; ++step) {
            const auto one = at(*paired, step / 40.0), other = at(*even, step / 40.0);
            crossed += crossings(one), crossed_even += crossings(other);
            least = std::min(least, area(one)), least_even = std::min(least_even, area(other));
        }
        expect(eq(crossed, 0)) << "even shares of the lengths cross " << crossed_even << " times";
        expect(least > 0.9 * small_area && least > least_even) << std::format("the least ink on the way {:.3f}, by even shares {:.3f}, the lighter letter {:.3f}", least, least_even, small_area);
        // Both ends are the letters themselves.
        for (const auto& [curves, letter] : {std::pair{at(*paired, 0), &capital}, std::pair{at(*paired, 1), &small}})
            for (const ShapeSegment& corner : letter->segments)
                expect(std::ranges::any_of(curves, [&](const ShapeCubic& one) { return std::hypot(one.end.x - corner.end.x, one.end.y - corner.end.y) < 1e-9; })) << "a corner lost";
    };

    "alike shapes keep the plain correspondence, bit for bit"_test = [] {
        Outline moved = capital;
        for (Vec2* point : {&moved.start}) *point = {point->x * 2 + 5, point->y * 2 - 3};
        for (ShapeSegment& one : moved.segments) one.end = {one.end.x * 2 + 5, one.end.y * 2 - 3};
        const auto paired = PreparedShapeMorph::prepare(capital.view(), moved.view()), even = PreparedShapeMorph::prepare(capital.view(), moved.view(), {.pair_features = false});
        expect(fatal(paired.has_value() && even.has_value()));
        const auto one = at(*paired, 0.37), other = at(*even, 0.37);
        expect(eq(one.size(), other.size()) && std::ranges::equal(one, other, [](const ShapeCubic& a, const ShapeCubic& b) { return a.start == b.start && a.end == b.end && a.control1 == b.control1 && a.control2 == b.control2; }));
    };
}};
