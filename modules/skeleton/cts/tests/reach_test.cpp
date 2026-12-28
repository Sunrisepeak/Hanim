// hanim.skeleton's reaching and standing on the procedural biped: a limb's end where it is asked to be, to a
// millimetre, all about its root, its bones as long as they were and its middle on one side; a chain and a look the
// same; feet held while a clip has them down, on level ground, up stairs and along a slope found by mlibs.geom's rays;
// the world contract on characters that stand; refusals.
import std;
import mlibs.cts;
import mlibs.geom;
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

struct Posed {
    std::shared_ptr<const skeleton::Rig> rig;
    skeleton::Pose                       pose;
    std::vector<skeleton::Mat4>          model;
    [[nodiscard]] std::uint32_t joint(std::string_view name) const { return *rig->skeleton.find(name); }
    [[nodiscard]] Vec3 at(std::uint32_t joint) const { return place_of(model[joint]); }
    void place() { model.resize(pose.size()), skeleton::model(rig->skeleton, pose, model); }
    [[nodiscard]] skeleton::Limb limb(std::string_view root, std::string_view middle, std::string_view end) const { return {.root = joint(root), .middle = joint(middle), .end = joint(end)}; }
};
// The biped `seconds` into a clip.
Posed posed(std::string_view clip, float seconds) {
    Posed out{.rig = skeleton::cts::rig(43, false)};
    out.pose.resize(out.rig->skeleton.size());
    skeleton::sample(out.rig->clips[*out.rig->clip(clip)], out.rig->skeleton, seconds, out.pose);
    out.place();
    return out;
}
Quat turned_of(const skeleton::Mat4& joint) { return math::decompose(joint)->rotation; }

// Ground as a mesh a ray meets through its tree: level to z = 1, then six steps of 15 cm by 30, then a slope of one in five.
struct Yard {
    geom::Mesh mesh;
    geom::Bvh  tree;
    Yard() {
        const auto strip = [&](float from, float low, float to, float high) {
            const auto first = static_cast<std::uint32_t>(mesh.positions.size());
            for (const Vec3 corner : {Vec3{-5, low, from}, Vec3{-5, high, to}, Vec3{5, high, to}, Vec3{5, low, from}}) mesh.positions.push_back(corner);
            for (const std::uint32_t corner : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(first + corner);
        };
        strip(-20, 0, 1, 0);
        for (int step = 0; step < 6; ++step) strip(1 + 0.3f * static_cast<float>(step), 0.15f * static_cast<float>(step + 1), 1.3f + 0.3f * static_cast<float>(step), 0.15f * static_cast<float>(step + 1));
        strip(2.8f, 0.9f, 22.8f, 4.9f);
        tree = geom::bvh_of(mesh);
    }
    [[nodiscard]] std::optional<skeleton::Ground> under(const geom::Ray& down, float farthest) const {
        const auto hit = geom::meet(down, mesh, tree, farthest);
        if (!hit) return std::nullopt;
        const Vec3 one = mesh.positions[mesh.indices[hit->item * 3]], other = mesh.positions[mesh.indices[hit->item * 3 + 1]], third = mesh.positions[mesh.indices[hit->item * 3 + 2]];
        Vec3 up = math::normalized(math::cross(other - one, third - one));
        if (up.y < 0) up = -up;
        return skeleton::Ground{down.from + down.along * hit->distance, up};
    }
    [[nodiscard]] float height(float z) const { return z < 1 ? 0 : z < 2.8f ? 0.15f * (1 + std::floor((z - 1) / 0.3f)) : 0.9f + (z - 2.8f) * 0.2f; }
};

std::expected<skeleton::Standing, skeleton::Error> standing(const skeleton::Rig& rig, skeleton::Underfoot ground = {}) {
    const auto joint = [&](std::string_view name) { return *rig.skeleton.find(name); };
    return skeleton::Standing::make(rig, {{joint("thigh_l"), joint("shin_l"), joint("foot_l")}, {joint("thigh_r"), joint("shin_r"), joint("foot_r")}}, joint("hips"), std::move(ground));
}

}  // namespace

UTest cases{"hanim.skeleton.reach", [] {
    "a limb's end is where it is asked to be, all about its root, its bones as long as they were; past its reach, straight toward it"_test = [] {
        const Posed walking = posed("walk", 0.3f);
        float worst = 0, stretched = 0, tilted = 0, straight = 0;
        std::size_t reached = 0, beyond = 0;
        for (const auto& [root, middle, end] : {std::array{"thigh_l", "shin_l", "foot_l"}, std::array{"arm_r", "forearm_r", "hand_r"}}) {
            const skeleton::Limb limb = walking.limb(root, middle, end);
            const Vec3 from = walking.at(limb.root);
            const float upper = math::length(walking.at(limb.middle) - from), lower = math::length(walking.at(limb.end) - walking.at(limb.middle));
            for (int turn = 0; turn < 24; ++turn)
                for (int rise = -4; rise <= 4; ++rise)
                    for (const float share : {0.35f, 0.6f, 0.9f, 0.999f, 1.2f}) {
                        const float about = static_cast<float>(turn) * std::numbers::pi_v<float> / 12, up = static_cast<float>(rise) * 0.35f;
                        const Vec3 along{std::cos(up) * std::sin(about), std::sin(up), std::cos(up) * std::cos(about)}, target = from + along * (share * (upper + lower));
                        Posed now = walking;
                        const float off = skeleton::reach(now.rig->skeleton, now.pose, limb, target);
                        now.place();
                        const float truly = math::length(now.at(limb.end) - target);
                        expect(std::abs(truly - off) < 1e-5f) << "it says how far off it is";
                        if (share <= 1) worst = std::max(worst, truly), ++reached;
                        else straight = std::max(straight, math::length(now.at(limb.end) - (from + along * (upper + lower)))), ++beyond;
                        stretched = std::max({stretched, std::abs(math::length(now.at(limb.middle) - from) - upper), std::abs(math::length(now.at(limb.end) - now.at(limb.middle)) - lower)});
                        tilted = std::max(tilted, math::angle_between(turned_of(now.model[limb.end]), turned_of(walking.model[limb.end])));
                    }
        }
        std::println("{} places within reach: {:.6f} mm off at most; {} beyond: {:.6f} mm from the farthest it reaches that way; a bone's length changes by {:.6f} mm, the end's turn by {:.6f} rad", reached, worst * 1e3,
                     beyond, straight * 1e3, stretched * 1e3, tilted);
        expect(worst < 1e-3f && straight < 1e-3f && stretched < 1e-5f && tilted < 1e-3f);
    };

    "a limb's middle stays on its side as its end goes along a line, and a straight limb bends toward its pole; half the weight, half the way"_test = [] {
        const Posed walking = posed("walk", 0.3f);
        const skeleton::Limb limb = walking.limb("thigh_l", "shin_l", "foot_l");
        const Vec3 start = walking.at(limb.end), goal = start + Vec3{0.1f, 0.35f, 0.25f};
        Vec3 before = walking.at(limb.middle);
        float most = 0;
        for (int step = 1; step <= 100; ++step) {
            Posed now = walking;
            (void)skeleton::reach(now.rig->skeleton, now.pose, limb, math::mix(start, goal, static_cast<float>(step) / 100));
            now.place();
            most = std::max(most, math::length(now.at(limb.middle) - before));
            before = now.at(limb.middle);
        }
        expect(most < 0.03f) << "the knee goes" << most << "m at most as the foot goes 4 mm";
        Posed half = walking;
        (void)skeleton::reach(half.rig->skeleton, half.pose, limb, goal, 0.5f);
        half.place();
        expect(math::length(half.at(limb.end) - math::mix(start, goal, 0.5f)) < 1e-4f);

        Posed rest = walking;
        rest.pose.assign(rest.rig->skeleton.rest().begin(), rest.rig->skeleton.rest().end());
        rest.place();
        for (const Vec3 pole : {Vec3{0, 0, 1}, Vec3{0, 0, -1}, Vec3{1, 0, 0}}) {
            Posed bent = rest;
            skeleton::Limb leg = limb;
            leg.pole = pole;
            const Vec3 lifted = rest.at(limb.end) + Vec3{0, 0.2f, 0};
            expect(skeleton::reach(bent.rig->skeleton, bent.pose, leg, lifted) < 1e-3f);
            bent.place();
            expect(math::dot(bent.at(limb.middle) - rest.at(limb.middle), pole) > 0.1f) << "the knee goes the way of its pole";
        }
    };

    "a chain of six joints reaches as a limb does, folded or in a line; said how far off past it"_test = [] {
        const Posed waving = posed("idle", 0.4f);
        skeleton::Chain chain;
        for (const std::string_view name : {"arm_l", "forearm_l", "hand_l", "finger0_0", "finger0_1", "finger0_2"}) chain.joints.push_back(waving.joint(name));
        const Vec3 from = waving.at(chain.joints.front());
        float whole = 0, worst = 0, stretched = 0;
        std::vector<float> lengths;
        for (std::size_t link = 1; link < chain.joints.size(); ++link) lengths.push_back(math::length(waving.at(chain.joints[link]) - waving.at(chain.joints[link - 1]))), whole += lengths.back();
        const auto tried = [&](Vec3 target) {
            Posed now = waving;
            const float off = skeleton::reach(now.rig->skeleton, now.pose, chain, target);
            now.place();
            for (std::size_t link = 1; link < chain.joints.size(); ++link)
                stretched = std::max(stretched, std::abs(math::length(now.at(chain.joints[link]) - now.at(chain.joints[link - 1])) - lengths[link - 1]));
            expect(std::abs(off - math::length(now.at(chain.joints.back()) - target)) < 1e-5f);
            return off;
        };
        for (int turn = 0; turn < 16; ++turn)
            for (const float share : {0.5f, 0.75f, 0.95f}) {
                const float about = static_cast<float>(turn) * std::numbers::pi_v<float> / 8;
                worst = std::max(worst, tried(from + Vec3{std::sin(about), 0.3f, std::cos(about)} * (share * whole / 1.044f)));
            }
        const Vec3 along = math::normalized(waving.at(chain.joints.back()) - from);
        const float in_line = tried(from + along * (0.6f * whole)), past = tried(from + along * (whole + 0.1f));
        std::println("a chain of six over {:.2f} m: {:.4f} mm off at most, in its own line {:.4f}; past it {:.4f} m; a link's length changes by {:.6f} mm", whole, worst * 1e3, in_line * 1e3, past, stretched * 1e3);
        expect(worst < 1e-3f && in_line < 1e-3f && stretched < 1e-5f && std::abs(past - 0.1f) < 1e-4f);
    };

    "a head looks at a place, its neck and chest sharing the turn; no further than it may, and how much is left"_test = [] {
        const Posed walking = posed("walk", 0.3f);
        const skeleton::Look eyes{.joints = {walking.joint("upper_chest"), walking.joint("neck"), walking.joint("head")}};
        const auto facing = [&](const Posed& now) { return math::rotate(turned_of(now.model[eyes.joints.back()]), Vec3{0, 0, 1}); };
        const Vec3 head = walking.at(eyes.joints.back());
        for (const Vec3 target : {head + Vec3{1, 0.3f, 2}, head + Vec3{-2, -0.4f, 1.5f}, head + Vec3{0.5f, 1, 1}}) {
            Posed now = walking;
            const float left = skeleton::look(now.rig->skeleton, now.pose, eyes, target);
            now.place();
            const Vec3 wanted = math::normalized(target - now.at(eyes.joints.back()));
            expect(eq(left, 0.0f) && math::length(facing(now) - wanted) < 1e-3f) << "off by" << math::length(facing(now) - wanted);
            const float neck = math::angle_between(now.pose[eyes.joints[1]].rotation, walking.pose[eyes.joints[1]].rotation), turned = math::length(facing(now) - facing(walking));
            expect(neck > 0.2f * turned && neck < 0.6f * turned) << "the neck takes a third or so:" << neck << "of" << turned;
        }
        Posed now = walking;
        const float left = skeleton::look(now.rig->skeleton, now.pose, eyes, head + Vec3{1, 0, -3});  // over its shoulder
        now.place();
        const float turned = 2 * math::length(math::log(math::between(facing(walking), facing(now))));
        expect(left > 0.5f && std::abs(turned - eyes.most) < 0.02f) << "turned" << turned << "with" << left << "left";
    };

    "feet stand: held while the clip has them down, to a millimetre, on level ground, up stairs and along a slope"_test = [] {
        const Yard yard;
        const auto rig = skeleton::cts::rig(23, true);
        const auto made = standing(*rig, [&](const geom::Ray& down, float farthest) { return yard.under(down, farthest); });
        expect(fatal(made.has_value())) << (made ? "" : made.error().text);
        const std::uint32_t hips = made->hips;
        for (const bool on : {false, true}) {
            skeleton::Crowd crowd(rig, skeleton::cts::strides(*rig), 1.0f / 120);
            crowd.add();
            skeleton::Character& hero = crowd.characters()[0];
            if (on) expect(hero.player.stand(std::make_shared<const skeleton::Standing>(*made)).has_value());
            (void)hero.stage.set("speed", 1.4f);
            struct Down {
                bool held = false;
                Vec3 at;
            };
            std::array<Down, 2> feet;
            std::array<bool, 2> planted{};
            float slid = 0, off = 0, sunk = 0, clip_slid = 0, held_for = 0;
            std::size_t under = 0;                   // steps a foot is over a centimetre under its height
            std::array<float, 2> bobbed{};           // the hips' change of speed: on the level, past it
            Vec3 hips_before;
            float hips_speed = 0;
            std::array<Vec3, 2> clip_at{};
            std::size_t holds = 0;
            for (int step = 0; step < 120 * 7; ++step) {
                crowd.step();
                // A character controller: as high as the ground it is over.
                skeleton::Motion placed = hero.player.placed();
                placed.moved.y = yard.height(placed.moved.z);
                hero.player.place(placed);
                const Vec3 hips_now = place_of(hero.player.world(hips));
                for (std::size_t foot = 0; foot < 2; ++foot) {
                    const std::uint32_t ankle = made->feet[foot].leg.end;
                    const float phase = hero.player.chosen().playing[0].time;
                    const bool down = made->feet[foot].planted[hero.player.chosen().playing[0].clip].at(phase);
                    if (!on) {
                        const Vec3 now = place_of(hero.player.world(ankle));
                        if (down && planted[foot]) clip_slid = std::max(clip_slid, math::length(Vec3{now.x - clip_at[foot].x, 0, now.z - clip_at[foot].z}));
                        if (!down || !planted[foot]) clip_at[foot] = now;
                        planted[foot] = down;
                        continue;
                    }
                    const skeleton::Stance::Step& stands = hero.player.stance().steps()[foot];
                    const Vec3 now = place_of(hero.player.world(ankle));  // after its owner put it on the ground: the feet stayed
                    off = std::max(off, math::length(now - stands.shown));
                    const float deep = yard.height(now.z) + made->feet[foot].sole - now.y;
                    sunk = std::max(sunk, deep), under += deep > 0.01f;
                    const bool held = stands.hold == skeleton::Stance::Step::Hold::held;
                    if (held && feet[foot].held) slid = std::max(slid, math::length(Vec3{now.x - feet[foot].at.x, 0, now.z - feet[foot].at.z})), held_for += 1.0f / 120;
                    if (held && !feet[foot].held) feet[foot].at = now, ++holds;
                    feet[foot].held = held;
                }
                if (on && step > 0) {
                    const float speed = (hips_now.y - hips_before.y) * 120;
                    float& most = bobbed[placed.moved.z < 0.8f ? 0 : 1];
                    if (step > 1) most = std::max(most, std::abs(speed - hips_speed));
                    hips_speed = speed;
                }
                hips_before = hips_now;
            }
            if (!on) std::println("as the clip has them, a foot that is down slides {:.0f} mm", clip_slid * 1e3);
            else {
                std::println("standing: {} holds, {:.1f} s of them; a held foot moves {:.4f} mm along the ground, an ankle is {:.4f} mm from where it is put at most; {:.0f} mm under its height over the ground at most, {} steps of {} over 10 mm",
                             holds, held_for, slid * 1e3, off * 1e3, sunk * 1e3, under, 2 * 120 * 7);
                std::println("the hips change speed by {:.2f} m/s in a step on the level (the clip's own keys), {:.2f} on the stairs and the slope; walked to z = {:.1f}, {:.2f} m up", bobbed[0], bobbed[1], hero.player.placed().moved.z,
                             hero.player.placed().moved.y);
                expect(holds >= 10 && held_for > 2) << "both feet, step after step";
                expect(slid < 1e-3f && off < 1e-3f);
                expect(under <= 8 && bobbed[1] < 2 * bobbed[0]) << "an edge is come up over before it is crossed, and the hips follow without a jolt";
                expect(hero.player.placed().moved.z > 6) << "past the stairs, on the slope";
            }
        }
    };

    "the world contract on characters that stand, on one thread and on four"_test = [] {
        mlibs::cts::against({.subject = "hanim.skeleton (standing)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.on = skeleton::cts::Family::On::stands}); });
        mlibs::cts::against({.subject = "hanim.skeleton (standing, 4 workers)"}, [] { skeleton::cts::declare(skeleton::cts::Family{.workers = 4, .on = skeleton::cts::Family::On::stands}); });
    };

    "refused with its place: no legs, a leg that is not one, another rig's standing"_test = [] {
        const auto rig = skeleton::cts::rig(23, false);
        const auto joint = [&](std::string_view name) { return *rig->skeleton.find(name); };
        expect(!skeleton::Standing::make(*rig, {}, joint("hips")).has_value());
        const auto upside = skeleton::Standing::make(*rig, {{joint("foot_l"), joint("shin_l"), joint("thigh_l")}}, joint("hips"));
        expect(!upside.has_value() && upside.error().text.contains("leg 0")) << (upside ? "" : upside.error().text);
        skeleton::Pose pose(rig->skeleton.rest().begin(), rig->skeleton.rest().end());
        const skeleton::Pose before = pose;
        expect(std::isinf(skeleton::reach(rig->skeleton, pose, skeleton::Limb{joint("foot_l"), joint("shin_l"), joint("thigh_l")}, {})) && pose == before) << "joints that are no limb: nothing moved";
        skeleton::Rig other = *rig;
        other.clips.pop_back();
        skeleton::Player player(std::make_shared<const skeleton::Rig>(std::move(other)));
        expect(!player.stand(std::make_shared<const skeleton::Standing>(*standing(*rig))).has_value()) << "made for five clips, the rig has four";
    };
}};
