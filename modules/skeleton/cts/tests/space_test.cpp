// hanim.skeleton's blend spaces on the procedural biped: the speed asked is the speed moved at, over the whole range
// between the clips; the feet down together in every clip mixed, and what that keeps of the stride; a parameter swept
// and jumped with no jump of the pose; a plane of directions; the world contract on characters that blend; refusals.
import std;
import mlibs.cts;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.cts;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace skeleton = hanim::skeleton;
using mlibs::math::Vec2;
using mlibs::math::Vec3;

namespace {

Vec3 place_of(const skeleton::Mat4& joint) { return {joint.at(3, 0), joint.at(3, 1), joint.at(3, 2)}; }

// A character on `machine`, its `speed` said and settled there.
skeleton::Crowd one_on(const std::shared_ptr<const skeleton::Rig>& rig, std::shared_ptr<skeleton::Machine> machine, float speed, float step = 1.0f / 60) {
    skeleton::Crowd crowd(rig, std::move(machine), step);
    expect(!crowd.refused().has_value()) << (crowd.refused() ? crowd.refused()->text : std::string());
    crowd.add();
    expect(crowd.characters()[0].stage.set("speed", speed).has_value());
    return crowd;
}

// How far apart the feet get, front to back, over the last lap and more.
float stride(skeleton::Crowd& crowd) {
    skeleton::Character& hero = crowd.characters()[0];
    const std::uint32_t left = *crowd.rig()->skeleton.find("foot_l"), right = *crowd.rig()->skeleton.find("foot_r");
    float widest = 0;
    for (int step = 0; step < 150; ++step) {
        crowd.step();
        widest = std::max(widest, std::abs(place_of(hero.player.model()[left]).z - place_of(hero.player.model()[right]).z));
    }
    return widest;
}

}  // namespace

UTest cases{"hanim.skeleton.space", [] {
    "the speed asked is the speed moved at: anywhere between standing, a walk and a run, over whole laps"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        const auto made = skeleton::Space::make(skeleton::cts::strides(*rig)->spaces[0], *rig);
        expect(fatal(made.has_value())) << (made ? "" : made.error().text);
        for (const float speed : {0.2f, 0.7f, 1.1f, 1.4f, 2.0f, 2.7f, 3.5f, 4.0f}) {
            // A lap at this speed: the clips' lengths by their weights.
            const auto shares = made->at({speed, 0});
            double lap = 0, weights = 0;
            for (std::uint32_t each = 0; each < shares.count; ++each) lap += shares.weights[each] * made->duration(shares.samples[each]), weights += shares.weights[each];
            expect(std::abs(weights - 1) < 1e-6 && std::abs(made->advanced(0, shares, lap) - made->round()) < 1e-6) << "a lap is" << lap;
            auto crowd = one_on(rig, skeleton::cts::strides(*rig), speed, static_cast<float>(lap / 64));
            for (int step = 0; step < 64 * 8; ++step) crowd.step();
            const double moved = crowd.characters()[0].player.placed().moved.z / (lap * 8);
            expect(std::abs(moved - speed) < 0.002 * speed) << std::format("asked {:.2f} m/s, moved at {:.4f}", speed, moved);
        }
    };

    "the feet are down together: a stride between a walk and a run is between theirs, where clips left to their own times cross each other's"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        auto walk = one_on(rig, skeleton::cts::strides(*rig), 1.4f), run = one_on(rig, skeleton::cts::strides(*rig), 4.0f), between = one_on(rig, skeleton::cts::strides(*rig), 2.7f);
        const float walked = stride(walk), ran = stride(run), mixed = stride(between);
        expect(mixed > walked && mixed < ran) << std::format("walk {:.3f} m, between {:.3f}, run {:.3f}", walked, mixed, ran);
        // Each clip mixed is at the same stretch between its feet's markers.
        const auto& chosen = between.characters()[0].player.chosen();
        expect(fatal(eq(chosen.count, 2u)));
        const float walk_round = chosen.playing[0].time / 1.0f, run_round = chosen.playing[1].time / 0.6f;
        expect(std::abs(walk_round - run_round) < 1e-5f) << walk_round << "of the walk," << run_round << "of the run";
        // The markers of one clip a quarter of a lap late, its poses with them: the mix is what it was.
        auto late = std::make_shared<skeleton::Rig>(*rig);
        skeleton::Clip& moved = late->clips[*late->clip("run")];
        const skeleton::Clip& kept = rig->clips[*rig->clip("run")];
        for (std::size_t joint = 0; joint < moved.joints.size(); ++joint) {
            auto& rotation = moved.joints[joint].rotation;
            for (std::size_t key = 0; key < rotation.times.size(); ++key) rotation.values[key] = skeleton::sample(kept.joints[joint].rotation, std::fmod(rotation.times[key] + 0.45f, 0.6f));
        }
        moved.compressed.reset();
        moved.markers = {{"foot_l_down", 0.15f}, {"foot_r_down", 0.45f}};
        auto shifted = one_on(late, skeleton::cts::strides(*late), 2.7f);
        expect(std::abs(stride(shifted) - mixed) < 0.02f) << "the same stride from a clip that starts elsewhere";
    };

    "swept from standing to a run, and jumped: no joint moves further in a step than at a run by more than the sweep adds"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        const std::uint32_t hand = *rig->skeleton.find("hand_r"), foot = *rig->skeleton.find("foot_l");
        const auto largest = [&](skeleton::Crowd& crowd, int steps, const auto& before_step) {
            skeleton::Character& hero = crowd.characters()[0];
            std::array<Vec3, 2> last{place_of(hero.player.model()[hand]), place_of(hero.player.model()[foot])};
            float furthest = 0;
            for (int step = 0; step < steps; ++step) {
                before_step(hero, step);
                crowd.step();
                const std::array<Vec3, 2> now{place_of(hero.player.model()[hand]), place_of(hero.player.model()[foot])};
                for (std::size_t each = 0; each < 2; ++each) furthest = std::max(furthest, mlibs::math::length(now[each] - last[each]));
                last = now;
            }
            return furthest;
        };
        auto run = one_on(rig, skeleton::cts::strides(*rig), 4.0f);
        const float running = largest(run, 300, [](auto&, int) {});
        auto swept = one_on(rig, skeleton::cts::strides(*rig), 0.0f);
        const float sweeping = largest(swept, 600, [](auto& hero, int step) { (void)hero.stage.set("speed", static_cast<float>(step) / 150.0f); });
        auto jumped = one_on(rig, skeleton::cts::strides(*rig), 0.0f);
        const float jumping = largest(jumped, 300, [](auto& hero, int step) {
            if (step % 47 == 20) (void)hero.stage.set("speed", step % 2 ? 0.0f : 4.0f);
        });
        std::println("furthest in a step: running {:.4f} m, swept {:.4f}, jumped {:.4f}", running, sweeping, jumping);
        expect(sweeping < running * 1.1f && jumping < running * 1.5f);
        // Settled at once, the jump is the pose's: what `settle` is for.
        auto abrupt = skeleton::cts::strides(*rig);
        abrupt->spaces[0].settle = 0;
        auto cut = one_on(rig, abrupt, 0.0f);
        expect(largest(cut, 300, [](auto& hero, int step) { if (step % 47 == 20) (void)hero.stage.set("speed", step % 2 ? 0.0f : 4.0f); }) > jumping * 1.5f);
    };

    "a plane: forward, back and to the sides; a clip's own place is that clip, between them three at most, all the way round"_test = [] {
        const auto rig = skeleton::cts::rig(23, true);
        const std::uint32_t idle = *rig->clip("idle"), walk = *rig->clip("walk"), run = *rig->clip("run");
        const skeleton::BlendSpace space{.name = "ways", .samples = {{idle, {0, 0}}, {walk, {0, 1.4f}}, {run, {0, 4}}, {walk, {1.4f, 0}}, {walk, {-1.4f, 0}}, {walk, {0, -1.4f}}},
                                         .across = 0, .along = 1, .sync = {"foot_l_down", "foot_r_down"}};
        const auto made = skeleton::Space::make(space, *rig);
        expect(fatal(made.has_value())) << (made ? "" : made.error().text);
        for (std::uint32_t each = 0; each < space.samples.size(); ++each) {
            const auto alone = made->at(space.samples[each].at);
            expect(alone.count == 1 && alone.samples[0] == each && alone.weights[0] == 1.0f);
        }
        std::array<float, 6> before{};
        float furthest = 0;
        for (int step = 0; step <= 720; ++step) {
            const double angle = step * 3.141592653589793 / 360;
            const auto shares = made->at({static_cast<float>(1.2 * std::sin(angle)), static_cast<float>(1.2 * std::cos(angle))});
            std::array<float, 6> now{};
            float sum = 0;
            for (std::uint32_t each = 0; each < shares.count; ++each) now[shares.samples[each]] = shares.weights[each], sum += shares.weights[each];
            expect(shares.count >= 1 && std::abs(sum - 1) < 1e-6f);
            if (step > 0)
                for (std::size_t each = 0; each < now.size(); ++each) furthest = std::max(furthest, std::abs(now[each] - before[each]));
            before = now;
        }
        expect(furthest < 0.03f) << "a weight changes by" << furthest << "at most in half a degree";
    };

    "the world contract on characters that blend, on one thread and on four"_test = [] {
        mlibs::cts::against({.subject = "hanim.skeleton (blend spaces)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.on = skeleton::cts::Family::On::blends}); });
        mlibs::cts::against({.subject = "hanim.skeleton (blend spaces, 4 workers)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.workers = 4, .on = skeleton::cts::Family::On::blends}); });
    };

    "refused with its place and the way out"_test = [] {
        const auto rig = skeleton::cts::rig(23, false);
        const auto refused = [&](const auto& change) {
            auto machine = skeleton::cts::strides(*rig);
            change(*machine);
            const auto made = skeleton::compile(*machine, *rig);
            return made ? std::string() : made.error().text;
        };
        expect(refused([](skeleton::Machine&) {}).empty());
        expect(refused([](skeleton::Machine& machine) { machine.spaces[0].samples.clear(); }).contains("no sample"));
        expect(refused([](skeleton::Machine& machine) { machine.spaces[0].samples[1].clip = 99; }).contains("clip 99"));
        expect(refused([](skeleton::Machine& machine) { machine.spaces[0].samples[1].at = {}; }).contains("at one place"));
        expect(refused([](skeleton::Machine& machine) { machine.spaces[0].across = 4; }).contains("parameter 4"));
        expect(refused([](skeleton::Machine& machine) { machine.states[0].space = 3; }).contains("blend space 3"));
        const std::string waits = refused([](skeleton::Machine& machine) {
            machine.states.push_back({.name = "stand"});
            machine.transitions = {{.from = 0, .to = 1, .when = {{.kind = skeleton::Condition::Kind::ended}}}};
        });
        expect(waits.contains("has no end")) << waits;
        auto turned = std::make_shared<skeleton::Rig>(*rig);
        turned->clips[*turned->clip("run")].markers = {{"foot_l_down", 0}, {"foot_l_down", 0.3f}};
        const auto other = skeleton::compile(*skeleton::cts::strides(*turned), *turned);
        expect(!other.has_value() && other.error().text.contains("the same way round")) << (other ? "" : other.error().text);
    };
}};
