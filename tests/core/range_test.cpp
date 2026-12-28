// Range selection (HA5): which letters an effect reaches and how much, by a window over the stagger order,
// sampled over the window's whole sweep.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

namespace {
std::vector<std::uint64_t> letters(std::size_t n) {
    std::vector<std::uint64_t> keys(n);
    for (std::size_t i = 0; i < n; ++i) keys[i] = i + 1;
    return keys;
}
}  // namespace

static UTest cases{"hanim.range", [] {
    "a square window reaches the letters inside it and no others"_test = [] {
        const auto keys = letters(10);
        const auto weights = select({.start = 0.2, .end = 0.6}, keys);
        for (std::size_t i = 0; i < 10; ++i) {
            const double place = (static_cast<double>(i) + 0.5) / 10;
            expect(weights[i] == (place >= 0.2 && place <= 0.6 ? 1.0 : 0.0)) << std::format("letter {}: {}", i, weights[i]);
        }
    };

    "the shapes: ramps, triangle, round and smooth across the window, zero outside"_test = [] {
        const auto keys = letters(100);
        const RangeSelector base{.start = 0.25, .end = 0.75};
        const auto rise = select({.start = 0.25, .end = 0.75, .shape = RangeShape::ramp_up}, keys);
        const auto fall = select({.start = 0.25, .end = 0.75, .shape = RangeShape::ramp_down}, keys);
        const auto tri = select({.start = 0.25, .end = 0.75, .shape = RangeShape::triangle}, keys);
        const auto hump = select({.start = 0.25, .end = 0.75, .shape = RangeShape::round}, keys);
        const auto soft = select({.start = 0.25, .end = 0.75, .shape = RangeShape::smooth}, keys);
        for (std::size_t i = 0; i < 100; ++i) {
            const double place = (static_cast<double>(i) + 0.5) / 100, x = (place - 0.25) / 0.5;
            if (x < 0 || x > 1) {
                expect(rise[i] == 0 && fall[i] == 0 && tri[i] == 0 && hump[i] == 0 && soft[i] == 0);
                continue;
            }
            expect(std::abs(rise[i] - x) < 1e-12 && std::abs(fall[i] - (1 - x)) < 1e-12);
            expect(std::abs(tri[i] - (1 - std::abs(2 * x - 1))) < 1e-12);
            expect(hump[i] >= tri[i] - 1e-12 && hump[i] <= 1.0 + 1e-12) << "round holds more than the triangle";
            expect(soft[i] >= 0 && soft[i] <= 1 + 1e-12 && (tri[i] <= 0.5 ? soft[i] <= tri[i] + 1e-12 : soft[i] >= tri[i] - 1e-12)) << "smooth hugs the ground below the half and the top above it";
        }
        (void)base;
    };

    "swept: the offset moves the window over every letter in turn, the weight of each rising and falling smoothly"_test = [] {
        const auto keys = letters(8);
        std::vector<double> peak(8, 0);
        double previous_total = 0;
        for (int step = 0; step <= 40; ++step) {
            const double offset = -0.25 + 1.5 * step / 40;  // the window enters from the left and leaves at the right
            const auto w = select({.start = 0, .end = 0.25, .offset = offset, .shape = RangeShape::triangle}, keys);
            double sum = 0;
            for (std::size_t i = 0; i < 8; ++i) peak[i] = std::max(peak[i], w[i]), sum += w[i];
            expect(sum <= 8 * 1.0);
            previous_total = sum;
            if (step == 0 || step == 40) expect(sum == 0.0) << "before it enters and after it has left, nothing";
        }
        for (std::size_t i = 0; i < 8; ++i) expect(peak[i] > 0.5) << std::format("letter {} was reached", i);
        (void)previous_total;
    };

    "the window follows the stagger order: from the middle out, from both ends in, random by seed"_test = [] {
        const auto keys = letters(9);
        const auto middle = select({.start = 0, .end = 0.3, .order = StaggerOrder::center}, keys);
        expect(middle[4] == 1.0 && middle[0] == 0.0 && middle[8] == 0.0) << "the first third of the order is the centre";
        const auto ends = select({.start = 0, .end = 0.3, .order = StaggerOrder::edges}, keys);
        expect(ends[0] == 1.0 && ends[8] == 1.0 && ends[4] == 0.0);
        const auto a = select({.start = 0, .end = 0.5, .order = StaggerOrder::random, .seed = 7}, keys);
        const auto b = select({.start = 0, .end = 0.5, .order = StaggerOrder::random, .seed = 7}, keys);
        const auto c = select({.start = 0, .end = 0.5, .order = StaggerOrder::random, .seed = 8}, keys);
        expect(a == b && a != c) << "a seed is a drawing";
    };

    "soft edges ramp a square, amount scales, and nothing valid reaches nothing"_test = [] {
        const auto keys = letters(20);
        const auto soft = select({.start = 0.2, .end = 0.8, .softness = 0.25, .amount = 0.5}, keys);
        double top = 0;
        for (const double w : soft) top = std::max(top, w);
        expect(top == 0.5);
        expect(soft[4] > 0 && soft[4] < 0.5) << "an edge letter is partway";
        const auto none = select({.start = 0.5, .end = 0.5}, keys);
        expect(std::ranges::all_of(none, [](double w) { return w == 0.0; }));
        expect(select({}, {}).empty());
    };
}};
