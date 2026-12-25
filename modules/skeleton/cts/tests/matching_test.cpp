// hanim.skeleton's motion matching on strolls made from formulas: the nearest moment the same by runs of boxes, by a tree and
// by measuring every one; a character asked to go somewhere goes there, turning as it is asked, without a
// jump of a joint; what a choice was made among, said; the world contract on characters that find their next pose; refusals.
import std;
import mlibs.stats;
import mlibs.cts;
import mlibs.geom;
import mlibs.geom.nearest;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace skeleton = hanim::skeleton;
namespace geom = mlibs::geom;
namespace math = mlibs::math;
using math::Quat;
using math::Vec3;

namespace {

Vec3 place_of(const skeleton::Mat4& joint) { return {joint.at(3, 0), joint.at(3, 1), joint.at(3, 2)}; }

struct Strolling {
    std::shared_ptr<const skeleton::Rig>     rig = skeleton::cts::stroller();
    std::shared_ptr<const skeleton::Moments> moments = std::make_shared<const skeleton::Moments>(*skeleton::Moments::make(*rig, skeleton::cts::strolls(*rig)));
};
const Strolling& strolling() {
    static const Strolling made;
    return made;
}
using Seeker = skeleton::Actor<skeleton::MatchingStage>;
// What a player holding a stick asks for over a minute: a walk, a run round corners, a stop.
Vec3 wish(double time) {
    if (time < 4) return {0, 0, 1.4f};
    if (time < 8) return {2.4f, 0, 2.4f};
    if (time < 12) return {3.2f, 0, -1};
    if (time < 15) return {};
    if (time < 20) return {-1.2f, 0, -0.8f};
    return {0, 0, 3};
}

}  // namespace

UTest cases{"hanim.skeleton.matching", [] {
    "the nearest of ten thousand moments of 27 numbers: by runs, by a tree and by every one the same"_test = [] {
        const skeleton::Moments& moments = *strolling().moments;
        expect(moments.dimensions() == 27u && moments.size() >= 10'000u) << moments.size();
        std::vector<double> numbers;
        for (std::uint32_t index = 0; index < moments.size(); ++index) numbers.insert(numbers.end(), moments.numbers(index).begin(), moments.numbers(index).end());
        const auto tree = geom::NearestTree::build(numbers, 27);
        expect(fatal(tree.has_value()));
        // What a character asks as it goes: from the moment that plays, the way of another, more or less.
        math::SplitMix64 seeds{11};
        std::vector<double> asked(27), by_runs, by_tree, by_all;
        const auto micros = [](auto&& search, std::vector<double>& into) {
            const auto start = std::chrono::steady_clock::now();
            search();
            into.push_back(std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count());
        };
        for (int query = 0; query < 2000; ++query) {
            const auto from = static_cast<std::uint32_t>(seeds.next() % moments.size()), to = static_cast<std::uint32_t>(seeds.next() % moments.size());
            for (std::size_t at = 0; at < 27; ++at) asked[at] = (at < 12 ? moments.numbers(to) : moments.numbers(from))[at] + (math::unit53(seeds.next()) - 0.5) * 0.2;
            skeleton::Moments::Found found;
            std::array<geom::Neighbour, 1> other{}, every{};
            micros([&] { found = moments.nearest(asked, from); }, by_runs);
            micros([&] { (void)tree->nearest(asked, other); }, by_tree);
            micros([&] { (void)geom::nearest_by_search(numbers, 27, asked, every); }, by_all);
            expect(found.index == other[0].index && found.cost == other[0].distance_squared && other == every);
            double sum = 0;
            for (const double part : moments.costs(asked, found.index)) sum += part;
            expect(std::abs(sum - found.cost) < 1e-9 * (1 + sum)) << "the parts add up to the cost";
        }
        // … and its own, as it goes after wishes that change: a whole choice, the search with what it is made from.
        std::vector<double> by_stage;
        skeleton::MatchingStage stage(strolling().moments);
        for (int frame = 0; frame < 60 * 60; ++frame) {
            stage.go(math::rotate(Quat::about({0, 1, 0}, static_cast<float>(frame / 90)), wish(std::fmod(frame / 60.0, 26))));
            const std::uint64_t searched = stage.last().step;
            skeleton::Choice choice;
            const auto start = std::chrono::steady_clock::now();
            stage.advance(*strolling().rig, 1.0f / 60, choice);
            const double took = std::chrono::duration<double, std::micro>(std::chrono::steady_clock::now() - start).count();
            if (stage.last().step != searched) by_stage.push_back(took);
        }
        // Timed for what it says; the budget is held by tests/bench (motion/skeleton-match-10k), in a release build.
        const auto told = [](std::string_view name, std::vector<double>& took) {
            std::ranges::sort(took);
            std::println("{}: p50 {:.1f} µs, p99 {:.1f} µs, {} searches", name, mlibs::stats::quantile(took, 0.5), mlibs::stats::quantile(took, 0.99), took.size());
        };
        std::println("{} moments of 27 numbers", moments.size());
        told("by runs", by_runs), told("by a tree", by_tree), told("by every one", by_all), told("a character's choice", by_stage);
    };

    "a character goes where it is asked: as fast, that way, facing it, and stands when asked; no joint jumps at a choice"_test = [] {
        Seeker hero(strolling().rig, skeleton::MatchingStage(strolling().moments));
        const std::size_t joints = strolling().rig->skeleton.size();
        constexpr float step = 1.0f / 60;
        std::vector<Vec3> before(joints), speed(joints);
        float jump_at_cut = 0, jump_else = 0;
        std::size_t cuts = 0;
        Vec3 from;
        for (int frame = 0; frame < 60 * 26; ++frame) {
            const double time = frame / 60.0;
            hero.stage.go(wish(time));
            const std::uint64_t searched = hero.stage.last().step;
            hero.step(step);
            const bool cut = hero.stage.last().step != searched && hero.stage.last().taken && frame > 0;
            cuts += cut;
            for (std::uint32_t joint = 0; joint < joints; ++joint) {
                const Vec3 now = place_of(hero.player.world(joint)), going = (now - before[joint]) * (1 / step);
                if (frame > 2) {
                    const float changed = math::length(going - speed[joint]);
                    float& most = cut ? jump_at_cut : jump_else;
                    most = std::max(most, changed);
                }
                before[joint] = now, speed[joint] = going;
            }
            // The last second of each wish: settled.
            for (const double end : {4.0, 8.0, 12.0, 15.0, 20.0, 26.0}) {
                if (frame == static_cast<int>(std::lround((end - 1) * 60))) from = hero.player.placed().moved;
                if (frame == static_cast<int>(std::lround(end * 60)) - 1) {
                    const Vec3 went = (hero.player.placed().moved - from) * (60.0f / 59), asked = wish(time);
                    const Vec3 facing = math::rotate(hero.player.placed().turned, Vec3{0, 0, 1});
                    const float off = math::length(asked) > 0 ? math::length(facing - math::normalized(asked)) : 0;
                    std::println("until {:>2} s: asked ({:.1f}, {:.1f}) m/s, went ({:.2f}, {:.2f}); facing {:.2f} rad off", end, asked.x, asked.z, went.x, went.z, off);
                    expect(math::length(went - asked) < 0.25f * std::max(1.0f, math::length(asked)) && off < 0.35f);
                }
            }
        }
        std::println("{} cuts in 26 s; a joint's speed changes in a step by {:.2f} m/s at most at a cut, {:.2f} elsewhere", cuts, jump_at_cut, jump_else);
        expect(cuts > 10 && jump_at_cut < std::max(2.0f, 1.5f * jump_else));
    };

    "a choice says what it was made among: the one that played, the best others, each part's cost; the same however often it is asked"_test = [] {
        Seeker hero(strolling().rig, skeleton::MatchingStage(strolling().moments));
        hero.stage.go({0, 0, 1.4f});
        expect(hero.stage.considered().empty()) << "before the first there is nothing to say";
        std::size_t kept = 0, taken = 0;
        for (int frame = 0; frame < 600; ++frame) {
            if (frame == 300) hero.stage.go({3, 0, 0});
            const std::uint64_t searched = hero.stage.last().step;
            hero.step(1.0f / 60);
            if (hero.stage.last().step == searched) continue;
            const auto among = hero.stage.considered(4);
            const auto& last = hero.stage.last();
            expect(fatal(!among.empty() && among.size() <= 5));
            expect(std::ranges::count_if(among, &skeleton::Considered::taken) == (last.taken ? 1 : 0));
            for (const skeleton::Considered& one : among) {
                double sum = 0;
                for (const double part : one.by_part) sum += part;
                expect(std::abs(sum - one.cost) < 1e-9 * (1 + one.cost));
                expect(one.cost >= last.cost) << "none is nearer than the one found";
            }
            if (last.taken) ++taken;
            else expect(among.front().played && last.cost >= last.kept_for * (1 - static_cast<double>(hero.stage.following().better))), ++kept;
        }
        expect(taken > 0 && kept > 0) << "it moves on, and it stays: " << taken << kept;
    };

    "the way is by what was asked and when: the same wishes, the same moments, whatever is read in between"_test = [] {
        std::array<std::vector<std::uint32_t>, 2> found;
        for (std::size_t run = 0; run < 2; ++run) {
            Seeker hero(strolling().rig, skeleton::MatchingStage(strolling().moments));
            for (int frame = 0; frame < 900; ++frame) {
                hero.stage.go(wish(frame / 60.0));
                hero.step(1.0f / 60);
                if (run == 1) (void)hero.stage.considered(3), (void)hero.player.world(3);
                found[run].push_back(hero.stage.last().found);
            }
        }
        expect(found[0] == found[1]);
    };

    "the world contract on characters that find their next pose, on one thread and on four"_test = [] {
        mlibs::cts::against({.subject = "hanim.skeleton (matching)"}, [] { skeleton::cts::declare(skeleton::cts::Seeking{}); });
        mlibs::cts::against({.subject = "hanim.skeleton (matching, 4 workers)"}, [] { skeleton::cts::declare(skeleton::cts::Seeking{.workers = 4}); });
    };

    "refused with its reason: no take, a clip or a foot that is not there, a take shorter than the way ahead"_test = [] {
        const auto rig = skeleton::cts::rig(23, false);
        const std::uint32_t hips = *rig->skeleton.find("hips"), foot = *rig->skeleton.find("foot_l");
        expect(!skeleton::Moments::make(*rig, {.hips = hips, .feet = {foot}}).has_value());
        expect(!skeleton::Moments::make(*rig, {.takes = {{.clip = 9, .loop = true}}, .hips = hips, .feet = {foot}}).has_value());
        expect(!skeleton::Moments::make(*rig, {.takes = {{.clip = 1, .loop = true}}, .hips = hips, .feet = {99}}).has_value());
        const auto brief = skeleton::Moments::make(*rig, {.takes = {{.clip = *rig->clip("run")}}, .hips = hips, .feet = {foot}});
        expect(!brief.has_value() && brief.error().text.contains("run")) << (brief ? "" : brief.error().text);
        const auto rounds = skeleton::Moments::make(*rig, {.takes = {{.clip = *rig->clip("run"), .loop = true}}, .hips = hips, .feet = {foot}});
        expect(rounds.has_value() && rounds->size() == 18u && rounds->dimensions() == 21u) << "0.6 s at 30 a second, one foot";
    };
}};
