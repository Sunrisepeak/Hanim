// hanim.skeleton:performance — a character's part written down: its pose at a time is a function of the time and the
// places alone, whatever was asked before; clips one after another without a jump, a fade interrupted among them; joints
// turned by keys; a head that looks and hands that reach for places that move; what cannot be done refused with why.
import std;
import mcpplibs.mtest;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.cts;

using namespace mcpplibs::mtest;
namespace skeleton = hanim::skeleton;
namespace math = mlibs::math;
using skeleton::Performance;
using skeleton::Performer;

namespace {

std::atomic<std::size_t> allocations{0};

constexpr std::size_t joints = 23;

float furthest(std::span<const math::Mat4> one, std::span<const math::Mat4> other) {
    float most = 0;
    for (std::size_t joint = 0; joint < one.size(); ++joint) {
        const math::Vec3 a{one[joint].at(3, 0), one[joint].at(3, 1), one[joint].at(3, 2)}, b{other[joint].at(3, 0), other[joint].at(3, 1), other[joint].at(3, 2)};
        most = std::max(most, math::length(a - b));
    }
    return most;
}
math::Vec3 place_of(const Performer& performer, std::uint32_t joint) {
    const math::Mat4& at = performer.model()[joint];
    return {at.at(3, 0), at.at(3, 1), at.at(3, 2)};
}
bool same(std::span<const math::Mat4> one, std::span<const math::Mat4> other) { return std::memcmp(one.data(), other.data(), one.size_bytes()) == 0; }

}  // namespace

void* operator new(std::size_t size) {
    allocations.fetch_add(1, std::memory_order_relaxed);
    if (void* got = std::malloc(size ? size : 1)) return got;
    std::abort();
}
void operator delete(void* what) noexcept { std::free(what); }
void operator delete(void* what, std::size_t) noexcept { std::free(what); }

UTest cases{"hanim.skeleton.performance", [] {
    const auto rig = skeleton::cts::rig(joints, true);
    const auto clip = [&](std::string_view name) { return *rig->clip(name); };
    const auto joint = [&](std::string_view name) { return *rig->skeleton.find(name); };

    "a clip plays as it is sampled; one after another they fade without a jump, a fade interrupted among them"_test = [&] {
        Performance does{.plays = {{.clip = clip("idle")}, {.clip = clip("walk"), .start = 1, .fade = 0.5}, {.clip = clip("run"), .start = 1.2, .fade = 0.4}}};
        auto performer = Performer::make(rig, does);
        expect(fatal(performer.has_value())) << (performer ? "" : performer.error().text);
        skeleton::Pose idle(rig->skeleton.size());
        std::vector<math::Mat4> model(rig->skeleton.size());
        skeleton::sample(rig->clips[clip("idle")], rig->skeleton, std::fmod(0.7f, rig->clips[clip("idle")].duration), idle);
        skeleton::model(rig->skeleton, idle, model);
        performer->pose(0.7);
        expect(furthest(performer->model(), model) < 1e-6f) << furthest(performer->model(), model);
        // Through both fades: a pose that goes on without a jump goes a quarter as far in a quarter of the time.
        const auto furthest_step = [&](int steps) {
            performer->pose(0.9);
            std::vector<math::Mat4> before(performer->model().begin(), performer->model().end());
            float most = 0;
            for (int step = 1; step <= steps; ++step) {
                performer->pose(0.9 + step / static_cast<double>(steps));
                most = std::max(most, furthest(performer->model(), before));
                std::ranges::copy(performer->model(), before.begin());
            }
            return most;
        };
        const float coarse = furthest_step(240), fine = furthest_step(960);
        expect(fine < coarse / 3) << coarse << " m in 1/240 s, " << fine << " in 1/960";
        std::println("    through two fades no joint moves further than {:.1f} mm in 1/240 s, {:.1f} in 1/960", coarse * 1000, fine * 1000);
    };

    "the pose is the time's: asked in any order, the same bits; nothing allocated"_test = [&] {
        Performance does{.plays = {{.clip = clip("walk")}, {.clip = clip("run"), .start = 0.8}}};
        does.turns.push_back({.joint = joint("spine"), .keys = {{0, {}, hanim::ease::smoothstep}, {1.5, math::Quat::about({0, 1, 0}, 0.8f)}}});
        does.looks.push_back({.joint = joint("head"), .place = 0});
        does.reaches.push_back({.joint = joint("hand_l"), .place = 1});
        auto forward = Performer::make(rig, does), scattered = Performer::make(rig, does);
        expect(fatal(forward.has_value() && scattered.has_value())) << (forward ? "" : forward.error().text);
        std::vector<std::vector<math::Mat4>> kept;
        const auto places = [](double time) { return std::array{math::Vec3{2, 1.6f, 2 * static_cast<float>(std::sin(time))}, math::Vec3{0.4f, 1.1f, 0.3f}}; };
        for (int step = 0; step < 90; ++step) {
            forward->pose(step / 45.0, places(step / 45.0));
            kept.emplace_back(forward->skin().begin(), forward->skin().end());
        }
        const std::size_t before = allocations.load();
        bool alike = true;
        for (int visit = 0; visit < 90; ++visit) {
            const int step = (visit * 37) % 90;
            scattered->pose(step / 45.0, places(step / 45.0));
            alike = alike && same(scattered->skin(), kept[static_cast<std::size_t>(step)]);
        }
        expect(eq(allocations.load() - before, 0u));
        expect(alike);
    };

    "a joint's turn is added to what plays, eased from key to key, held before the first and after the last"_test = [&] {
        Performance does;
        does.turns.push_back({.joint = joint("spine"), .keys = {{1, {}, hanim::ease::smoothstep}, {2, math::Quat::about({0, 1, 0}, 1.0f)}}});
        auto performer = Performer::make(rig, does);
        expect(fatal(performer.has_value()));
        const auto turned = [&](double time) {
            performer->pose(time);
            const math::Quat by = math::conjugate(rig->skeleton.rest()[joint("spine")].rotation) * performer->local()[joint("spine")].rotation;
            return 2 * std::atan2(by.y, by.w);
        };
        expect(std::abs(turned(0)) < 1e-6f && std::abs(turned(1.5) - 0.5f) < 1e-5f && std::abs(turned(1.25) - 0.15625f) < 1e-5f && std::abs(turned(9) - 1) < 1e-5f) << turned(1.25);
    };

    "a head follows a place and a hand holds one while the character walks: how far each ended is said"_test = [&] {
        Performance does{.plays = {{.clip = clip("walk")}}};
        does.looks.push_back({.joint = joint("head"), .shared = 2, .place = 0});
        does.reaches.push_back({.joint = joint("hand_l"), .place = 1});
        does.reaches.push_back({.joint = joint("hand_r"), .bends = 3, .place = 2});
        expect(does.places() == 3u);
        auto performer = Performer::make(rig, does);
        expect(fatal(performer.has_value())) << (performer ? "" : performer.error().text);
        float worst = 0, chain = 0, off = 0;
        for (int step = 0; step < 60; ++step) {
            const float time = static_cast<float>(step) / 60;
            // A ball ahead, going from one side to the other; a rail for each hand.
            const std::array places{math::Vec3{1.5f * std::sin(time * 6), 1.7f, 2}, math::Vec3{0.3f, 1.15f, 0.3f}, math::Vec3{-0.3f, 1.15f, 0.3f}};
            performer->pose(time, places);
            worst = std::max(worst, math::length(place_of(*performer, joint("hand_l")) - places[1]));
            chain = std::max(chain, performer->apart()[1]);
            const math::Mat4& head = performer->model()[joint("head")];
            const math::Vec3 ahead = math::normalized(math::Vec3{head.at(2, 0), head.at(2, 1), head.at(2, 2)}), toward = math::normalized(places[0] - place_of(*performer, joint("head")));
            off = std::max(off, math::length(ahead - toward));
        }
        expect(worst < 0.001f) << worst << " m";
        expect(chain < 0.001f) << chain << " m";
        expect(off < 0.002f) << off;
        std::println("    a hand on a rail through a walk: {:.4f} mm at the most, by a chain of three {:.4f} mm; the head {:.2f} mrad from what it watches", worst * 1000, chain * 1000, off * 1000);
        // Out of reach: said, the arm straight toward it. No place given: left as it plays.
        const std::array far{math::Vec3{0, 1.7f, 2}, math::Vec3{5, 1.15f, 0}};
        performer->pose(0, far);
        expect(performer->apart()[0] > 3 && performer->apart()[1] == 0) << performer->apart()[0];
    };

    "a reach is come to from its start and left at its end, over its fade: before and after, as the character plays"_test = [&] {
        Performance plain{.plays = {{.clip = clip("walk")}}}, does = plain;
        does.reaches.push_back({.joint = joint("hand_l"), .place = 0, .when = {.start = 1, .until = 3, .fade = 0.5}});
        auto playing = Performer::make(rig, plain), reaching = Performer::make(rig, does);
        expect(fatal(playing.has_value() && reaching.has_value()));
        const std::array rail{math::Vec3{0.3f, 1.15f, 0.3f}};
        const auto hand = [&](Performer& one, double time) { return one.pose(time, rail), place_of(one, joint("hand_l")); };
        for (const double time : {0.5, 1.0, 3.5, 5.0}) expect(hand(*playing, time) == hand(*reaching, time)) << time;
        for (const double time : {1.5, 2.2, 3.0}) expect(math::length(hand(*reaching, time) - rail[0]) < 0.001f) << time;
        const float whole = math::length(hand(*playing, 1.25) - rail[0]), halfway = math::length(hand(*reaching, 1.25) - rail[0]);
        expect(halfway > 0.05f * whole && halfway < 0.95f * whole) << halfway << " m of " << whole;
    };

    "what cannot be done is refused with why"_test = [&] {
        expect(!Performer::make(rig, {.reaches = {{.joint = joint("hand_l"), .when = {.start = 2, .until = 1}}}})) << "over before it is begun";
        const auto why = [&](Performance does) {
            auto made = Performer::make(rig, std::move(does));
            return made ? std::string("made") : made.error().text;
        };
        expect(why({.plays = {{.clip = 99}}}).contains("clip 99"));
        expect(why({.plays = {{.clip = 0, .start = 1}, {.clip = 0, .start = 0.5}}}).contains("starts rise"));
        expect(why({.turns = {{.joint = 0, .keys = {{1, {}}, {1, {}}}}}}).contains("keys rise"));
        expect(why({.reaches = {{.joint = joint("hips"), .bends = 2}}}).contains("joints above `hips`")) << why({.reaches = {{.joint = joint("hips"), .bends = 2}}});
        expect(why({.looks = {{.joint = joint("head"), .facing = {0, 0, 0}}}}).contains("faces some way"));
    };
}};
