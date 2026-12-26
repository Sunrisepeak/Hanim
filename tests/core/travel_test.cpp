// Going to a place as a hand does (hanim.core:travel): the whole way sampled — its ends, its middle, taken over on the
// way, passed without stopping, its end moving —, how long it takes, and the trail behind it.
import std;
import hanim.core;
import mlibs.testing;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

namespace {

double length(Vec2 way) { return std::hypot(way.x, way.y); }
Vec2 minus(Vec2 one, Vec2 other) { return {one.x - other.x, one.y - other.y}; }

// The speed read off the places a hundred-thousandth of a second apart.
Vec2 seen_speed(const Travel& travel, double time) {
    constexpr double step = 1e-5;
    const Vec2 before = travel.at(seconds(time - step)), after = travel.at(seconds(time + step));
    return {(after.x - before.x) / (2 * step), (after.y - before.y) / (2 * step)};
}

}  // namespace

static UTest cases{"hanim.travel", [] {

    "from rest to rest: exact at both ends, quickest in the middle, bowed towards the top by no more than the rules say"_test = [] {
        const Travel travel = Travel::standing({1, 1}).onward(seconds(2), {500, 500});
        expect(travel.at(seconds(0)) == Vec2{1, 1} && travel.at(seconds(2)) == Vec2{1, 1});
        expect(travel.at(travel.arrives()) == Vec2{500, 500} && travel.at(seconds(9)) == Vec2{500, 500});
        const double start = travel.starts().count(), whole = travel.arrives().count() - start;
        double quickest = 0, when = 0, off = 0, gone = -1;
        for (int step = 1; step < 200; ++step) {
            const double u = step / 200.0;
            const Vec2 at = travel.at(seconds(start + whole * u));
            const double speed = length(travel.velocity(seconds(start + whole * u)));
            if (speed > quickest) quickest = speed, when = u;
            off = std::max(off, (at.x - at.y) / std::numbers::sqrt2);  // how far off the straight way, the top side positive
            const double along = (at.x + at.y) / std::numbers::sqrt2;
            expect(along > gone) << "it never goes back";
            gone = along;
        }
        expect(std::abs(when - 0.5) < 0.02) << std::format("quickest at {}", when);
        const double distance = length({499, 499});
        expect(std::abs(off - std::min(48.0, 0.08 * distance)) < 0.1) << std::format("bowed by {} of {}", off, distance);
        expect(length(travel.velocity(travel.starts())) < 1e-9 && length(travel.velocity(travel.arrives())) < 1e-9);
    };

    "the farther, the longer, and the smaller what stands there; never out of the rules' bounds"_test = [] {
        const TravelRules rules;
        double last = 0;
        for (const double distance : {20.0, 100.0, 300.0, 700.0}) {
            const double takes = travel_time(distance, rules).count();
            expect(takes > last && takes >= 0.12 && takes <= 0.6) << std::format("{} px in {} s", distance, takes);
            last = takes;
        }
        expect(travel_time(1e6, rules) == rules.most && travel_time(0, rules) == seconds(0));
        expect(travel_time(300, {.size = 200}) < travel_time(300, {.size = 8}));
        expect(travel_time(300, {.pace = 2}) == travel_time(300, rules) / 2.0);
    };

    "taken over on its way: neither the place nor the speed jumps, wherever it is taken over"_test = [] {
        const Travel first = Travel::standing({0, 0}).onward(seconds(0), {600, 100});
        for (const double when : {0.02, 0.1, 0.25, 0.4}) {
            const Travel next = first.onward(seconds(when), {100, 400});
            expect(length(minus(next.at(seconds(when)), first.at(seconds(when)))) < 1e-9);
            expect(length(minus(next.velocity(seconds(when)), first.velocity(seconds(when)))) < 1e-6);
            expect(next.at(next.arrives()) == Vec2{100, 400});
            // … and what is said of its speed is how it goes.
            for (const double u : {0.2, 0.5, 0.8}) {
                const double time = when + (next.arrives().count() - when) * u;
                expect(length(minus(next.velocity(seconds(time)), seen_speed(next, time))) < 1e-2) << std::format("at {}", time);
            }
        }
    };

    "places passed without stopping: at each one in turn, still going"_test = [] {
        const std::array<Vec2, 4> places{{{0, 0}, {200, 0}, {300, 150}, {100, 300}}};
        Travel travel = Travel::standing(places[0]);
        double at = 0;
        for (std::size_t next = 1; next < places.size(); ++next) {
            const Vec2 passing = next + 1 < places.size() ? Vec2{(places[next + 1].x - places[next - 1].x) / 0.8, (places[next + 1].y - places[next - 1].y) / 0.8} : Vec2{};
            travel = travel.onward(seconds(at), places[next], {}, passing);
            at = travel.arrives().count();
            expect(travel.at(travel.arrives()) == places[next]);
            expect(length(minus(travel.velocity(travel.arrives()), passing)) < 1e-9);
        }
    };

    "what it goes to moves meanwhile: it arrives where that is then"_test = [] {
        const Travel travel = Travel::standing({0, 0}).onward(seconds(0), {300, 0});
        const Vec2 now{300, 80};
        expect(travel.at(seconds(0), now) == Vec2{0, 0} && travel.at(travel.arrives(), now) == now);
        expect(length(minus(travel.at(seconds(0.001), now), travel.at(seconds(0.001)))) < 0.01) << "no jump as it sets out";
        // Gone on from there, not from where the end was as it set out.
        const Travel next = travel.ending(now).onward(travel.arrives(), {0, 0});
        expect(next.at(next.starts()) == now);
    };

    "the trail: where it has been, now first, thinner towards its end; none once it rests"_test = [] {
        const Travel travel = Travel::standing({0, 0}).onward(seconds(0), {400, 0});
        const auto where = [&](seconds time) { return travel.at(time); };
        std::array<TrailPoint, 9> behind;
        const double middle = travel.arrives().count() / 2;
        expect(eq(trail(where, seconds(middle), {.lasts = seconds(0.16)}, behind), behind.size()));
        expect(behind.front().at == travel.at(seconds(middle)) && behind.front().left == 1 && behind.back().left == 0);
        for (std::size_t index = 1; index < behind.size(); ++index) expect(behind[index].at.x < behind[index - 1].at.x && behind[index].left < behind[index - 1].left);
        expect(eq(trail(where, travel.arrives() + seconds(0.17), {.lasts = seconds(0.16)}, behind), std::size_t{0}));
        expect(eq(trail(where, seconds(-1), {}, behind), std::size_t{0}));
    };

    "the same bits on every compiler"_test = [] {
        const Travel travel = Travel::standing({3, 7}).onward(seconds(0.5), {811, 293}).onward(seconds(0.7), {40, 500});
        mlibs::testing::Hash hash;
        for (int step = 0; step <= 64; ++step) {
            const Vec2 at = travel.at(seconds(0.7 + step * 0.01));
            hash.f64(at.x), hash.f64(at.y);
        }
        expect(eq(hash.hex(), std::string("f0375fade4b919fb")));
    };
}};
