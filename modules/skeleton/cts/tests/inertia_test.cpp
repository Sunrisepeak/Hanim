// hanim.skeleton's inertial transitions: at a cut a joint is where it was and moves as fast as it did, at any step
// length, in every joint and in the way the character goes; interrupted at any moment, a cut out of a cut; the same
// however time is cut up, and gone at the time asked; saved, restored and played again to the same bits.
import std;
import mlibs.cts;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace skeleton = hanim::skeleton;
using mlibs::math::Quat;
using mlibs::math::Vec3;

namespace {

// Two ways of moving that have nothing to do with each other: a joint a metre from the other's place, turned
// another way, each at a speed of its own.
skeleton::Transform first_way(double time) {
    return {.translation = {static_cast<float>(1.5 * time), 1, 0}, .rotation = Quat::about({0, 0, 1}, static_cast<float>(2.0 * time))};
}
skeleton::Transform second_way(double time) {
    return {.translation = {0, static_cast<float>(0.4 * std::sin(3 * time)), 0.5f}, .rotation = Quat::about({1, 1, 0}, static_cast<float>(1.2 + 0.7 * time)), .scale = {1.1f, 1.1f, 1.1f}};
}
double turned(const Quat& from, const Quat& to) { return 2.0 * mlibs::math::length(mlibs::math::log(mlibs::math::aligned(mlibs::math::normalized(to * mlibs::math::conjugate(from)), Quat{}))); }
Vec3 turning(const Quat& from, const Quat& to, double seconds) { return mlibs::math::log(mlibs::math::aligned(mlibs::math::normalized(to * mlibs::math::conjugate(from)), Quat{})) * static_cast<float>(2 / seconds); }
Vec3 going(Vec3 from, Vec3 to, double seconds) { return (to - from) * static_cast<float>(1 / seconds); }

// `first_way` cut at time 0 to `second_way`, `step` at a time, over `seconds`; a place a step from −2 on.
std::vector<skeleton::Transform> cut(double step, float seconds, double until) {
    std::vector<skeleton::Transform> out{first_way(-2 * step), first_way(-step), first_way(0)};
    skeleton::Inertia inertia;
    const std::array earlier{out[1]}, shown{out[2]}, next{second_way(0)}, after{second_way(step)};
    inertia.start(earlier, shown, static_cast<float>(step), next, after, static_cast<float>(step), seconds);
    for (int index = 1; index * step <= until + 1e-9; ++index) {
        inertia.advance(static_cast<float>(step));
        std::array pose{second_way(index * step)};
        inertia.apply(pose);
        out.push_back(pose[0]);
    }
    return out;
}

Vec3 place_of(const skeleton::Mat4& joint) { return {joint.at(3, 0), joint.at(3, 1), joint.at(3, 2)}; }

}  // namespace

UTest cases{"hanim.skeleton.inertia", [] {
    "at a cut a joint is where it was and moves as fast as it did: the change of speed goes to nothing with the step"_test = [] {
        double last_move = 0, last_turn = 0;
        for (const double step : {1.0 / 240, 1.0 / 960, 1.0 / 3840}) {
            const auto shown = cut(step, 0.3f, 0.1);
            double most_move = 0, most_turn = 0;
            for (std::size_t at = 2; at < 6; ++at) {  // the steps either side of the cut and the next ones
                const Vec3 move = going(shown[at].translation, shown[at + 1].translation, step) - going(shown[at - 1].translation, shown[at].translation, step);
                const Vec3 turn = turning(shown[at].rotation, shown[at + 1].rotation, step) - turning(shown[at - 1].rotation, shown[at].rotation, step);
                most_move = std::max<double>(most_move, mlibs::math::length(move)), most_turn = std::max<double>(most_turn, mlibs::math::length(turn));
            }
            const double jump = mlibs::math::length(going(first_way(0).translation, second_way(step).translation, step));
            std::println("steps of 1/{:.0f} s: the speed changes by {:.3f} m/s and {:.3f} rad/s at most in a step; a plain cut's by {:.0f} m/s", 1 / step, most_move, most_turn, jump);
            if (last_move > 0) expect(most_move < last_move / 3 && most_turn < last_turn / 3) << "four times the steps, a quarter of the change";
            last_move = most_move, last_turn = most_turn;
        }
        expect(last_move < 1 && last_turn < 2);
    };

    "the same however time is cut up, within a hundredth at the time asked, then gone"_test = [] {
        skeleton::Inertia fine, coarse;
        const std::array<skeleton::Transform, 1> earlier{}, shown{skeleton::Transform{{1, 0, 0}, Quat::about({0, 1, 0}, 2.0f)}}, next{};
        fine.start(earlier, shown, 0, next, next, 0, 0.4f), coarse.start(earlier, shown, 0, next, next, 0, 0.4f);  // both from rest
        const auto left = [&](const skeleton::Inertia& inertia) {
            std::array pose = next;
            inertia.apply(pose);
            return pose[0];
        };
        for (int step = 0; step < 100; ++step) fine.advance(0.004f);
        coarse.advance(0.4f);
        const auto one = left(fine), other = left(coarse);
        expect(mlibs::math::length(one.translation - other.translation) < 1e-5f && turned(one.rotation, other.rotation) < 1e-5) << "100 steps and one";
        expect(one.translation.x < 0.0102f && one.translation.x > 0.005f && turned(Quat{}, one.rotation) < 2 * 0.0102) << "a hundredth of a metre left:" << one.translation.x;
        for (int step = 0; step < 60 && fine.running(); ++step) fine.advance(1.0f / 60);
        expect(!fine.running() && left(fine) == next[0]) << "gone: the pose that plays, exactly";
    };

    "a character cut from a run to standing: no joint and no way jumps, where a plain cut's do; cut again while it goes over"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        // The most a joint's speed changes in a step, m/s, and the character's, over the four steps from each cut on (the
        // clips have corners of their own elsewhere: a knee that stops bending).
        struct Seen {
            float joint = 0, way = 0;
        };
        const auto run = [&](std::shared_ptr<skeleton::Machine> machine, float step, bool plain) {
            for (skeleton::Transition& transition : machine->transitions) {
                transition.fade = plain ? 0.0f : 0.25f;
            }
            skeleton::Crowd crowd(rig, machine, step);
            crowd.add();
            skeleton::Character& hero = crowd.characters()[0];
            Seen seen;
            std::vector<Vec3> at(rig->skeleton.size()), speeds(rig->skeleton.size());
            Vec3 stood = hero.player.placed().moved, went{};
            const int second = static_cast<int>(std::lround(1 / step));
            const int to_run = second / 4, to_stand = second + second / 10, to_walk = second + second / 5;  // … before it stood
            for (int index = 0; index < 3 * second; ++index) {
                if (index == to_run) (void)hero.stage.set("speed", 3.0f);
                if (index == to_stand) (void)hero.stage.set("speed", 0.5f), (void)hero.stage.set("halt", 1);
                if (index == to_walk) (void)hero.stage.set("speed", 1.0f);
                crowd.step();
                const bool cut = std::ranges::any_of(std::array{to_run, to_stand, to_walk}, [&](int at) { return index >= at && index < at + 4; });
                for (std::size_t joint = 0; joint < at.size(); ++joint) {
                    const Vec3 now = place_of(hero.player.model()[joint]), speed = (now - at[joint]) * (1 / step);
                    if (cut) seen.joint = std::max(seen.joint, mlibs::math::length(speed - speeds[joint]));
                    at[joint] = now, speeds[joint] = speed;
                }
                const Vec3 now = hero.player.placed().moved, way = (now - stood) * (1 / step);
                if (cut) seen.way = std::max(seen.way, mlibs::math::length(way - went));
                stood = now, went = way;
            }
            return seen;
        };
        const Seen plain = run(skeleton::cts::machine(*rig, true), 1.0f / 240, true), coarse = run(skeleton::cts::machine(*rig, true), 1.0f / 60, false),
                   fine = run(skeleton::cts::machine(*rig, true), 1.0f / 240, false), faded = run(skeleton::cts::machine(*rig), 1.0f / 240, false);
        std::println("the most a joint's speed changes in 1/240 s: {:.2f} m/s inertial, {:.2f} faded, {:.0f} cut; the character's: {:.3f}, {:.3f}, {:.2f}; in 1/60 s, inertial: {:.2f} and {:.3f}", fine.joint, faded.joint,
                     plain.joint, fine.way, faded.way, plain.way, coarse.joint, coarse.way);
        expect(fine.joint < plain.joint / 50) << "no joint jumps";
        expect(fine.joint < coarse.joint / 2 && fine.way < coarse.way / 2) << "smaller with the step: a speed that changes, not one that jumps";
        expect(plain.way > 1 && fine.way < plain.way / 8) << "the way it goes does not either";
    };

    "the world contract on characters that cut, on one thread and on four; restored in the middle of one, the same bits"_test = [] {
        mlibs::cts::against({.subject = "hanim.skeleton (inertial)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.on = skeleton::cts::Family::On::cuts}); });
        mlibs::cts::against({.subject = "hanim.skeleton (inertial, 4 workers)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.workers = 4, .on = skeleton::cts::Family::On::cuts}); });
        skeleton::Crowd crowd = skeleton::cts::cutters(4);
        for (int step = 0; step < 40; ++step) crowd.step();
        for (skeleton::Character& character : crowd.characters()) (void)character.stage.set("halt", 1);
        // An image taken between the write and the step it cuts at, and one while the poses go over.
        for (const int steps : {0, 4}) {
            for (int step = 0; step < steps; ++step) crowd.step();
            skeleton::Crowd other = skeleton::cts::cutters(4);
            expect(other.restore(crowd.save()).has_value() && eq(other.state_hash(), crowd.state_hash()));
            if (steps > 0) expect(crowd.characters()[1].player.settling() && other.characters()[1].player.settling());
            skeleton::Crowd on = crowd;
            for (int step = 0; step < 60; ++step) on.step(), other.step();
            expect(eq(other.state_hash(), on.state_hash())) << steps << "steps after the write";
        }
    };

    "sent to a state by its inertia where the machine cuts; refused where its characters keep no pose, with the way out"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        skeleton::Crowd cuts(rig, skeleton::cts::machine(*rig, true)), fades(rig, skeleton::cts::machine(*rig));
        cuts.add(), fades.add();
        for (int step = 0; step < 10; ++step) cuts.step(), fades.step();
        expect(cuts.characters()[0].stage.set("speed", 0.5f).has_value() && cuts.characters()[0].stage.go("run", 0.3f, true).has_value());
        cuts.step();
        expect(cuts.characters()[0].player.settling() && eq(cuts.characters()[0].player.chosen().count, 1u)) << "the run alone is sampled, the pose on its way to it";
        const auto refused = fades.characters()[0].stage.go("run", 0.3f, true);
        expect(!refused.has_value() && refused.error().text.contains("make one so, or mix")) << (refused ? "" : refused.error().text);
        expect(eq(fades.characters()[0].stage.current(), 0u)) << "nothing changed";
    };
}};
