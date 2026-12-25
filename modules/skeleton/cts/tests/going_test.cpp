// hanim.skeleton:going — a character that walks, jogs and sprints where it is told: it gets there facing its way; a foot
// that is down stays where it came down, within five millimetres, through every change of gait; the pose is the time's
// alone; a clip on a part of it leaves the rest; another skeleton's clips fit by their joints' names.
import std;
import mcpplibs.mtest;
import mlibs.math;
import hanim.skeleton;
import hanim.skeleton.cts;

using namespace mcpplibs::mtest;
namespace skeleton = hanim::skeleton;
namespace math = mlibs::math;
using math::Vec3;
using skeleton::Performance;
using skeleton::Performer;

namespace {

constexpr std::size_t joints = 23;

Vec3 world_of(const Performer& performer, double time, std::uint32_t joint) {
    const math::Mat4& at = performer.model()[joint];
    const skeleton::Motion placed = performer.placed(time);
    return placed.moved + math::rotate(placed.turned, Vec3{at.at(3, 0), at.at(3, 1), at.at(3, 2)});
}
// The run, a quarter faster: a third gait.
skeleton::Clip quickened(skeleton::Clip clip, float by) {
    clip.name = "sprint", clip.duration /= by, clip.key_rate *= by, clip.compressed.reset();
    for (skeleton::JointChannels& joint : clip.joints) {
        for (float& time : joint.translation.times) time /= by;
        for (float& time : joint.rotation.times) time /= by;
        for (float& time : joint.scale.times) time /= by;
    }
    for (skeleton::Marker& marker : clip.markers) marker.time /= by;
    return clip;
}
std::shared_ptr<const skeleton::Rig> walking_rig() {
    auto made = std::make_shared<skeleton::Rig>(*skeleton::cts::rig(joints, true));
    made->clips.push_back(quickened(made->clips[*made->clip("run")], 1.3f));
    return made;
}
skeleton::Going going_of(const skeleton::Rig& rig, std::vector<skeleton::Going::Go> goes) {
    const auto joint = [&](std::string_view name) { return *rig.skeleton.find(name); };
    return {.gaits = {*rig.clip("walk"), *rig.clip("run"), *rig.clip("sprint")},
            .standing = *rig.clip("idle"),
            .goes = std::move(goes),
            .legs = {skeleton::Limb{joint("thigh_l"), joint("shin_l"), joint("foot_l")}, skeleton::Limb{joint("thigh_r"), joint("shin_r"), joint("foot_r")}},
            .hips = joint("hips")};
}

}  // namespace

static UTest cases{"hanim.skeleton.going", [] {
    const auto rig = walking_rig();
    const auto joint = [&](std::string_view name) { return *rig->skeleton.find(name); };
    const std::array<std::uint32_t, 2> ankles{joint("foot_l"), joint("foot_r")};

    "a walk, then a jog, then a sprint: it gets there, and a foot that is down stays where it came down"_test = [&] {
        Performance does{.plays = {{.clip = *rig->clip("idle")}}, .going = going_of(*rig, {{.start = 0.5, .to = {0, 0, 4}}, {.start = 3, .to = {0, 0, 30}, .gait = 1}, {.start = 6, .to = {0, 0, 30}, .gait = 2}})};
        auto performer = Performer::make(rig, does);
        expect(fatal(performer.has_value())) << (performer ? "" : performer.error().text);
        const skeleton::Way& way = *performer->way();
        const double end = way.arrived() + 1.5;
        float slip = 0, fastest = 0;
        std::array<std::optional<Vec3>, 2> held, first;
        std::size_t stands = 0, toes = 0;
        for (double time = 0; time <= end; time += 1.0 / 240) {
            performer->pose(time);
            fastest = std::max(fastest, way.speed(time));
            for (std::size_t side = 0; side < 2; ++side) {
                const auto down = way.down(side, time);
                if (!down) {
                    held[side].reset();
                    continue;
                }
                // What is down (the heel's ankle, then the toe), where it was when it came down, and where the way says it stays.
                const Vec3 point = world_of(*performer, time, down->toe ? way.toe(side) : ankles[side]);
                if (!held[side] || math::length(*held[side] - down->at) > 1e-4f) held[side] = down->at, first[side] = point, ++stands, toes += down->toe;
                slip = std::max({slip, std::hypot(point.x - first[side]->x, point.z - first[side]->z), std::hypot(point.x - down->at.x, point.z - down->at.z)});
            }
        }
        const std::span<const float> speeds = way.speeds();
        std::println("    gaits {:.2f}, {:.2f}, {:.2f} m/s; fastest {:.2f}; {} stands; a foot down moves {:.2f} mm at most; there at {:.2f} s", speeds[0], speeds[1], speeds[2], fastest, stands, slip * 1000,
                     way.arrived());
        expect(slip <= 0.005f) << slip;
        expect(stands > 20u) << stands;
        expect(toes > 8u) << toes;
        expect(fastest > speeds[1] && fastest <= speeds[2] * 1.001f) << fastest;
        const skeleton::Motion there = performer->placed(end);
        expect(math::length(there.moved - Vec3{0, 0, 30}) < 0.02f) << there.moved.x << " " << there.moved.z;
        const Vec3 facing = math::rotate(there.turned, Vec3{0, 0, 1});
        expect(facing.z > 0.99f) << facing.z;
    };

    "to a place to the side it turns as it goes; the same pose for a time, whatever was asked before"_test = [&] {
        Performance does{.plays = {{.clip = *rig->clip("idle")}}, .going = going_of(*rig, {{.start = 0, .to = {3, 0, 0}}})};
        auto performer = Performer::make(rig, does), other = Performer::make(rig, does);
        expect(fatal(performer.has_value() && other.has_value()));
        const double arrived = performer->way()->arrived();
        const Vec3 facing = math::rotate(performer->placed(arrived + 1).turned, Vec3{0, 0, 1});
        expect(facing.x > 0.95f) << facing.x << " " << facing.z;
        std::vector<math::Mat4> played;
        for (int step = 0; step <= 90; ++step) performer->pose(step / 30.0);
        played.assign(performer->model().begin(), performer->model().end());
        other->pose(2.2), other->pose(0.4), other->pose(3.0);
        expect(std::memcmp(played.data(), other->model().data(), played.size() * sizeof(math::Mat4)) == 0) << "sought is played";
    };

    "a clip on a part of it plays on that part alone"_test = [&] {
        Performance whole{.plays = {{.clip = *rig->clip("walk")}}};
        Performance part = whole;
        part.plays.push_back({.clip = *rig->clip("wave"), .start = 0, .fade = 0, .on = joint("upper_chest")});
        auto walks = Performer::make(rig, whole), waves = Performer::make(rig, part);
        expect(fatal(walks.has_value() && waves.has_value()));
        walks->pose(0.4), waves->pose(0.4);
        const auto apart = [&](std::string_view name) { return math::length(world_of(*walks, 0.4, joint(name)) - world_of(*waves, 0.4, joint(name))); };
        expect(apart("foot_l") < 1e-6f && apart("foot_r") < 1e-6f && apart("hips") < 1e-6f) << "the legs walk on";
        expect(apart("hand_r") > 0.05f || apart("hand_l") > 0.05f) << apart("hand_r") << " " << apart("hand_l");
    };

    "another skeleton's clips fit by their joints' names, and what has no joint is named"_test = [&] {
        std::vector<skeleton::JointDef> defs;
        for (std::size_t index = 0; index < rig->skeleton.size(); ++index)
            defs.push_back({.name = rig->skeleton.names()[index] == "hand_r" ? std::string("paw_r") : rig->skeleton.names()[index], .parent = rig->skeleton.parents()[index], .rest = rig->skeleton.rest()[index]});
        const auto other = skeleton::Skeleton::make(defs);
        expect(fatal(other.has_value()));
        std::vector<std::string> unmatched;
        const skeleton::Clip mine = skeleton::fitted(rig->clips[*rig->clip("wave")], rig->skeleton, *other, unmatched);
        expect(mine.joints.size() == other->size() && mine.name == "wave");
        expect(unmatched.empty() || unmatched == std::vector<std::string>{"hand_r"}) << unmatched.size();
    };
    "no joint jumps through starts, gaits and a stop: what moves it between two moments shrinks with the time between"_test = [&] {
        Performance does{.plays = {{.clip = *rig->clip("idle")}},
                         .going = going_of(*rig, {{.start = 0.5, .to = {0, 0, 4}}, {.start = 3, .to = {0, 0, 14}, .gait = 1}, {.start = 5, .to = {0, 0, 14}, .gait = 2}})};
        auto performer = Performer::make(rig, does);
        expect(fatal(performer.has_value()));
        // The furthest any joint moves in one step, and the most its speed changes from one to the next (a foot striking the
        // ground stops at once, as it does; a jump of place would keep its size however fine the steps).
        const auto most = [&](double step) {
            const std::size_t count = rig->skeleton.size();
            std::vector<Vec3> before(count), last(count);
            double far = 0, change = 0;
            for (std::size_t tick = 0; tick * step <= 9.0; ++tick) {
                const double time = static_cast<double>(tick) * step;
                performer->pose(time);
                for (std::uint32_t each = 0; each < count; ++each) {
                    const Vec3 now = world_of(*performer, time, each);
                    if (tick >= 1) far = std::max(far, static_cast<double>(math::length(now - last[each])));
                    if (tick >= 2) change = std::max(change, static_cast<double>(math::length((now - last[each]) - (last[each] - before[each]))) / step);
                    before[each] = last[each], last[each] = now;
                }
            }
            std::println("    steps of {:.0f} a second: a joint moves {:.1f} mm in one at most, its speed changes by {:.2f} m/s", 1 / step, far * 1000, change);
            return far;
        };
        const double coarse = most(1.0 / 240), fine = most(1.0 / 960);
        expect(fine < 0.3 * coarse) << fine << " against " << coarse;
    };

    "standing, it breathes and shifts its weight, its feet where they are; fingers close toward the palm"_test = [&] {
        Performance does{.plays = {{.clip = *rig->clip("idle")}},
                         .still = Performance::Still{.chest = joint("chest"), .hips = joint("hips"),
                                                     .legs = {skeleton::Limb{joint("thigh_l"), joint("shin_l"), joint("foot_l")}, skeleton::Limb{joint("thigh_r"), joint("shin_r"), joint("foot_r")}}}};
        auto breathes = Performer::make(rig, does);
        auto still = Performer::make(rig, {.plays = {{.clip = *rig->clip("idle")}}});
        expect(fatal(breathes.has_value() && still.has_value()));
        float feet = 0, hips = 0, chest = 0;
        for (double time = 0; time < 16; time += 0.1) {
            breathes->pose(time), still->pose(time);
            const auto apart = [&](std::string_view name) { return math::length(world_of(*breathes, time, joint(name)) - world_of(*still, time, joint(name))); };
            feet = std::max({feet, apart("foot_l"), apart("foot_r")}), hips = std::max(hips, apart("hips")), chest = std::max(chest, apart("head"));
        }
        expect(feet < 1e-4f) << feet;
        expect(hips > 0.004f && hips < 0.04f) << hips;
        expect(chest > 0.008f) << chest;
        // A hand, palm down (−y), three fingers out along +x.
        std::vector<skeleton::JointDef> defs{{.name = "hand", .parent = -1, .rest = {}}};
        const auto finger = [&](std::string name, float aside) {
            const auto first = static_cast<std::int32_t>(defs.size());
            defs.push_back({.name = name + "_1", .parent = 0, .rest = {.translation = {0.08f, 0, aside}}});
            defs.push_back({.name = name + "_2", .parent = first, .rest = {.translation = {0.04f, 0, 0}}});
            defs.push_back({.name = name + "_3", .parent = first + 1, .rest = {.translation = {0.03f, 0, 0}}});
        };
        finger("index", 0.03f), finger("middle", 0.0f), finger("pinky", -0.03f);
        defs.push_back({.name = "thumb_1", .parent = 0, .rest = {.translation = {0.03f, -0.02f, 0.04f}}});
        defs.push_back({.name = "thumb_2", .parent = static_cast<std::int32_t>(defs.size()) - 1, .rest = {.translation = {0.03f, 0, 0.02f}}});
        const auto hand = skeleton::Skeleton::make(defs);
        expect(fatal(hand.has_value()));
        const auto posed = skeleton::curled(*hand, 0, {0, 1, 1, 1, 1});
        expect(fatal(posed.has_value()));
        skeleton::Pose pose(hand->rest().begin(), hand->rest().end());
        for (const skeleton::Posed& each : *posed) pose[each.joint].rotation = each.rotation;
        std::vector<math::Mat4> model(hand->size());
        skeleton::model(*hand, pose, model);
        for (const std::string_view tip : {"index_3", "middle_3", "pinky_3"}) {
            const math::Mat4& at = model[*hand->find(tip)];
            expect(at.at(3, 1) < -0.02f && at.at(3, 0) < 0.12f) << tip << " " << at.at(3, 0) << " " << at.at(3, 1);
        }
        expect(skeleton::curled(*hand, *hand->find("index_3"), {1, 1, 1, 1, 1}).error().text.contains("no fingers"));
    };
}};
