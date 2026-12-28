// hanim.core:shutter (HA4, D-360): the instants of a frame's exposure and their weights — a box's equal slices, the
// phase and angle placing them, a soft shutter's ramps, one sample the frame's own instant, the budget, the refusals,
// and the same bits on every call.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using hanim::seconds;

namespace {

constexpr seconds frame{1.0 / 60};

bool same_bits(const std::vector<hanim::Exposure>& one, const std::vector<hanim::Exposure>& other) {
    if (one.size() != other.size()) return false;
    for (std::size_t index = 0; index < one.size(); ++index)
        if (std::bit_cast<std::uint64_t>(one[index].at.count()) != std::bit_cast<std::uint64_t>(other[index].at.count()) ||
            std::bit_cast<std::uint64_t>(one[index].weight) != std::bit_cast<std::uint64_t>(other[index].weight))
            return false;
    return true;
}

}  // namespace

static UTest cases{"hanim.core shutter", [] {
    "a box shutter: equal slices of the open interval, sampled at their middles, equal weights"_test = [] {
        const auto at = hanim::exposures({.angle = 180, .samples = 4}, seconds{2.0}, frame);
        expect(eq(at.size(), std::size_t{4}));
        const double open = frame.count() * 0.5;
        for (std::size_t index = 0; index < at.size(); ++index) {
            expect(near(at[index].at.count(), 2.0 + open / 4 * (static_cast<double>(index) + 0.5), 1e-15)) << index;
            expect(near(at[index].weight, 0.25, 1e-15)) << index;
        }
    };

    "the phase places the exposure about the frame's instant, the angle sizes it"_test = [] {
        const auto centred = hanim::exposures({.angle = 180, .phase = -90, .samples = 2}, seconds{1.0}, frame);
        expect(near(centred[0].at.count() + centred[1].at.count(), 2.0, 1e-15)) << "centred: the instants straddle the frame's own";
        const auto ending = hanim::exposures({.angle = 360, .phase = -360, .samples = 2}, seconds{1.0}, frame);
        expect(ending[1].at.count() < 1.0 && ending[0].at.count() < ending[1].at.count()) << "ending at it: all before";
        const auto whole = hanim::exposures({.angle = 360, .samples = 8}, seconds{1.0}, frame);
        expect(near(whole.back().at.count() - whole.front().at.count(), frame.count() * 7 / 8, 1e-15)) << "a whole frame's time, 8 samples";
    };

    "a soft shutter weighs its middle most, its weights add to 1, and the ends ramp"_test = [] {
        const auto soft = hanim::exposures({.angle = 360, .softness = 0.5, .samples = 16}, seconds{0}, frame);
        double total = 0;
        for (const auto& one : soft) total += one.weight;
        expect(near(total, 1.0, 1e-12));
        expect(soft[0].weight < soft[4].weight && soft[4].weight < soft[8].weight) << "rising to the middle";
        expect(near(soft[0].weight, soft[15].weight, 1e-15) && near(soft[3].weight, soft[12].weight, 1e-15)) << "falling the same way";
        const auto box = hanim::exposures({.angle = 360, .softness = 0, .samples = 16}, seconds{0}, frame);
        for (const auto& one : box) expect(near(one.weight, 1.0 / 16, 1e-15));
    };

    "one sample, or no angle, is the frame's own instant: no blur"_test = [] {
        const auto one = hanim::exposures({.angle = 180, .phase = -90, .samples = 1}, seconds{3.0}, frame);
        expect(one.size() == 1u && one[0].at.count() == 3.0 && one[0].weight == 1.0);
        const auto none = hanim::exposures({.angle = 0, .samples = 8}, seconds{3.0}, frame);
        expect(none.size() == 1u && none[0].at.count() == 3.0 && none[0].weight == 1.0);
    };

    "a smaller buffer takes the instants of a shutter with that many samples; the budget gives how many to pay for"_test = [] {
        std::array<hanim::Exposure, 2> two{};
        expect(eq(hanim::sample({.angle = 180, .samples = 8}, seconds{0}, frame, two), std::size_t{2}));
        const auto direct = hanim::exposures({.angle = 180, .samples = 2}, seconds{0}, frame);
        expect(same_bits(direct, {two.begin(), two.end()}));
        const hanim::Shutter wide{.angle = 180, .samples = 16};
        expect(eq(hanim::affordable(wide, seconds{0.004}, seconds{0.001}), std::uint32_t{4}));
        expect(eq(hanim::affordable(wide, seconds{1.0}, seconds{0.001}), std::uint32_t{16})) << "never more than asked";
        expect(eq(hanim::affordable(wide, seconds{0.0004}, seconds{0.001}), std::uint32_t{1})) << "no blur, not a dropped frame";
    };

    "refused: what is not a shutter writes nothing"_test = [] {
        std::array<hanim::Exposure, 4> out{};
        for (const hanim::Shutter bad : {hanim::Shutter{.angle = -1}, hanim::Shutter{.angle = 721}, hanim::Shutter{.angle = std::numeric_limits<double>::quiet_NaN()},
                                         hanim::Shutter{.softness = 0.6}, hanim::Shutter{.samples = 0}, hanim::Shutter{.samples = hanim::Shutter::most + 1},
                                         hanim::Shutter{.phase = std::numeric_limits<double>::infinity()}}) {
            expect(!hanim::valid(bad));
            expect(eq(hanim::sample(bad, seconds{0}, frame, out), std::size_t{0}));
        }
        expect(eq(hanim::sample({}, seconds{0}, frame, std::span<hanim::Exposure>{}), std::size_t{0}));
    };

    "the same shutter and frame give the same bits, in any order of frames"_test = [] {
        const hanim::Shutter shutter{.angle = 200, .phase = -50, .softness = 0.3, .samples = 12};
        auto render = hanim::Clock::render({24, 1});
        std::vector<std::vector<hanim::Exposure>> forward, backward;
        for (std::int64_t at = 0; at < 20; ++at) {
            render.seek(at);
            forward.push_back(hanim::exposures(shutter, render.now(), render.frame_rate().frame_duration()));
        }
        for (std::int64_t at = 19; at >= 0; --at) {
            render.seek(at);
            backward.push_back(hanim::exposures(shutter, render.now(), render.frame_rate().frame_duration()));
        }
        std::ranges::reverse(backward);
        for (std::size_t index = 0; index < forward.size(); ++index) expect(same_bits(forward[index], backward[index])) << "frame " << index;
    };
}};
