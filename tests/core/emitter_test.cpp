// Presentation particles (the world plan's WO13): the particles alive at a moment found from that moment alone — in
// any order of asking, the same bits; ballistic without drag, slowed toward the terminal speed with it; a stream's
// count steady at its rate times its life; a burst all born at once and all gone after the longest life.
import std;
import hanim.core;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
using namespace hanim;

namespace {

// Every number of every particle, in order: two samples that agree have the same.
std::vector<double> numbers_of(std::span<const EmittedParticle> particles) {
    std::vector<double> out;
    for (const EmittedParticle& one : particles)
        out.insert(out.end(), {static_cast<double>(one.index), one.age, one.at.x, one.at.y, one.at.z, one.velocity.x, one.size, one.color.r, one.color.a});
    return out;
}

}  // namespace

static UTest cases{"hanim.emitter", [] {
    "a moment is found from itself: asked in any order, after any other, the same bits"_test = [] {
        const Emitter sparks{.seed = 7, .at = {0, 1, 0}, .scatter = {0.1, 0, 0.1}, .cone = 0.6, .speed = 3, .speed_spread = 1, .rate = 120, .count = 0, .life = 0.6, .life_spread = 0.2, .drag = 1.5};
        const std::vector<double> direct = numbers_of(sample(sparks, 2.25));
        std::vector<EmittedParticle> reused;
        for (const double other : {9.0, 0.1, 2.25 - 1.0 / 120, 2.25})
            sample(sparks, other, reused);
        expect(numbers_of(reused) == direct) << "after other moments, the same";
        expect(numbers_of(sample(sparks, 2.25 + 1.0 / 240)) != direct) << "half a 60 Hz step later is another frame";
        expect(sample(sparks, -1).empty()) << "nothing before it starts";
    };

    "without drag a particle flies as thrown: x₀ + v₀t + ½gt²; its velocity v₀ + gt"_test = [] {
        const Emitter thrown{.seed = 3, .at = {1, 2, 3}, .cone = 0, .speed = 4, .count = 1, .life = 5, .size_from = 0.1, .size_to = 0.1};
        const auto at = sample(thrown, 0.5);
        expect(fatal(at.size() == 1u));
        expect(std::abs(at[0].at.x - 1) < 1e-12 && std::abs(at[0].at.z - 3) < 1e-12);
        expect(std::abs(at[0].at.y - (2 + 4 * 0.5 - 0.5 * 9.8 * 0.25)) < 1e-12) << at[0].at.y;
        expect(std::abs(at[0].velocity.y - (4 - 9.8 * 0.5)) < 1e-12);
        expect(std::abs(at[0].age - 0.1) < 1e-12 && at[0].size == 0.1);
    };

    "with drag it slows toward g ÷ drag: the place is the velocity's integral"_test = [] {
        const Emitter slowed{.seed = 5, .direction = {1, 0, 0}, .cone = 0, .speed = 10, .count = 1, .life = 20, .drag = 2};
        const auto late = sample(slowed, 10);
        expect(fatal(late.size() == 1u));
        expect(std::abs(late[0].velocity.y + 9.8 / 2) < 1e-6 && std::abs(late[0].velocity.x) < 1e-6) << "at its terminal speed";
        // The place's change over a short time is the velocity's mean.
        const double at = 1.0, step = 1e-4;
        const auto before = sample(slowed, at), after = sample(slowed, at + step);
        const double mean_x = (before[0].velocity.x + after[0].velocity.x) / 2;
        expect(std::abs((after[0].at.x - before[0].at.x) / step - mean_x) < 1e-6);
    };

    "a stream holds rate × life alive; a burst is all born at its start and all gone after the longest life"_test = [] {
        const Emitter stream{.seed = 11, .rate = 200, .count = 0, .life = 0.5};
        const std::size_t alive = sample(stream, 5).size();
        expect(alive >= 99 && alive <= 101) << alive;
        expect(alive <= most_alive(stream));
        const Emitter burst{.seed = 13, .count = 64, .start = 1, .life = 0.4, .life_spread = 0.1};
        expect(sample(burst, 0.99).empty() && sample(burst, 1).size() == 64u);
        expect(sample(burst, 1.5).empty()) << "the longest life is 0.5 s";
        const Emitter cut{.seed = 17, .rate = 100, .count = 10, .life = 10};
        expect(sample(cut, 5).size() == 10u) << "a stream of 10 stops at 10";
    };

    "births are the rule a simulation spawns by: each step's numbers abut, and a birth is where sample starts it"_test = [] {
        const Emitter drip{.seed = 23, .at = {0, 2, 0}, .rate = 45, .count = 0, .life = 3};
        std::uint64_t next = 0;
        for (int step = 0; step < 120; ++step) {
            const auto [first, last] = born_within(drip, step / 60.0, (step + 1) / 60.0);
            expect(first == next) << "no number skipped or born twice";
            next = last;
        }
        expect(next == 90u) << next;
        const Birth born = birth(drip, 30);
        const auto seen = sample(drip, born.time);
        const auto found = std::ranges::find(seen, 30u, &EmittedParticle::index);
        expect(fatal(found != seen.end()));
        expect(found->at == born.at && found->velocity == born.velocity);
    };

    "within the cone, every way about the axis; faded toward the end of its life"_test = [] {
        const Emitter fountain{.seed = 19, .direction = {0, 0, 1}, .cone = 0.3, .speed = 1, .count = 500, .life = 1, .gravity = {0, 0, 0}};
        double least = 1, sum_x = 0;
        for (const EmittedParticle& one : sample(fountain, 0.5)) {
            least = std::min(least, one.velocity.z);
            sum_x += one.velocity.x;
        }
        expect(least >= std::cos(0.3) - 1e-12) << "none outside the cone";
        expect(std::abs(sum_x / 500) < 0.02) << "about the axis evenly";
        const auto end = sample(fountain, 0.999);
        expect(end.front().color.a < 0.01f && end.front().size < 0.001);
    };
}};
