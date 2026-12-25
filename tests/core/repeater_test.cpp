// Repeaters (HA5): copies each a step further, sampled over a course of the count and the offset.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

static UTest cases{"hanim.repeater", [] {
    "copies by multiples of the step; the growth compounds as powers; opacity mixed evenly from first to last"_test = [] {
        const auto copies = repeat({.copies = 4, .shift = {10, 5}, .turn = 0.5, .growth = {0.9, 0.5}, .first_opacity = 1, .last_opacity = 0.4});
        expect(copies.size() == 4u);
        if (copies.size() != 4) return;
        for (std::size_t i = 0; i < 4; ++i) {
            const double k = static_cast<double>(i);
            expect(copies[i].index == i && copies[i].step == k);
            expect(copies[i].transform.tx == 10 * k && copies[i].transform.ty == 5 * k && copies[i].transform.rotate == 0.5 * k);
            expect(std::abs(copies[i].transform.sx - std::pow(0.9, k)) < 1e-14 && std::abs(copies[i].transform.sy - std::pow(0.5, k)) < 1e-14);
            expect(std::abs(copies[i].opacity - (1 - 0.6 * k / 3)) < 1e-14);
        }
        expect(copies[0].transform == Transform2D{}) << "the first copy is the original";
    };

    "a count that grows brings its copies in by fading, so the course has no jump"_test = [] {
        double before = 0;
        for (int i = 0; i <= 40; ++i) {
            const double count = 1 + 4.0 * i / 40;  // 1 → 5
            const auto copies = repeat({.copies = count, .shift = {10, 0}});
            double ink = 0;
            for (const auto& c : copies) ink += c.opacity;
            expect(std::abs(ink - count) < 1e-12) << std::format("the visible amount of copies is the count, {} vs {}", ink, count);
            expect(ink >= before) << "monotone";
            before = ink;
        }
        expect(repeat({.copies = 0}).empty() && repeat({.copies = -3}).empty());
        expect(repeat({.copies = std::numeric_limits<double>::quiet_NaN()}).empty());
    };

    "the offset carries the whole row along the steps; later below reverses the order of drawing"_test = [] {
        const auto row = repeat({.copies = 3, .offset = 0.5, .shift = {10, 0}});
        expect(row[0].transform.tx == 5 && row[1].transform.tx == 15 && row[2].transform.tx == 25);
        // The offset animated by a motion, interrupted halfway: the row's first copy follows it.
        Motion<double> slide(0.0);
        slide.tween_to(seconds{0}, 2.0, seconds{1}, ease::linear);
        slide.tween_to(seconds{0.5}, 0.0, seconds{1}, ease::linear);
        for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0, 1.5}) {
            const auto copies = repeat({.copies = 2, .offset = slide.value(seconds{t}), .shift = {10, 0}});
            expect(std::abs(copies[0].transform.tx - 10 * slide.value(seconds{t})) < 1e-12);
        }
        const auto under = repeat({.copies = 3, .shift = {10, 0}, .later_above = false});
        expect(under[0].index == 2u && under[2].index == 0u);
    };
}};
